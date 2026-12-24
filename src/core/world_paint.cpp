#include "core/world_paint.h"

#include "core/map_canvas.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <optional>
#include <thread>

namespace dnd {

namespace {

const std::array<GroundInfo, kGroundCount> kGrounds = {{{"grass", "Grassland"},
                                                        {"forest", "Forest"},
                                                        {"jungle", "Jungle"},
                                                        {"savanna", "Savanna"},
                                                        {"farmland", "Farmland"},
                                                        {"swamp", "Swamp"},
                                                        {"hills", "Hills"},
                                                        {"rock", "Rock"},
                                                        {"desert", "Desert"},
                                                        {"badlands", "Badlands"},
                                                        {"tundra", "Tundra"},
                                                        {"snow", "Snow"},
                                                        {"ice", "Ice"},
                                                        {"volcanic", "Volcanic"},
                                                        {"wasteland", "Wasteland"},
                                                        {"pine-forest", "Pine forest"},
                                                        {"mixed-woods", "Mixed woods"}}};

constexpr float kCell = static_cast<float>(kPaintCell);

std::uint32_t hashOf(std::uint32_t seed, int x, int y) {
    std::uint32_t h =
        seed * 374761393u + static_cast<std::uint32_t>(x) * 668265263u + static_cast<std::uint32_t>(y) * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
float unitOf(std::uint32_t h) { return static_cast<float>(h & 0xffff) / 65536.0f; }

int floorOf(float v) {
    const int i = static_cast<int>(v);
    return v < static_cast<float>(i) ? i - 1 : i;
}

float noise(std::uint32_t seed, float x, float y) { // 0..1
    const int ix = floorOf(x), iy = floorOf(y);
    const float fx = x - static_cast<float>(ix), fy = y - static_cast<float>(iy);
    const float sx = fx * fx * (3 - 2 * fx), sy = fy * fy * (3 - 2 * fy);
    const float a = unitOf(hashOf(seed, ix, iy)), b = unitOf(hashOf(seed, ix + 1, iy)),
                c = unitOf(hashOf(seed, ix, iy + 1)), d = unitOf(hashOf(seed, ix + 1, iy + 1));
    const float top = a + (b - a) * sx, bottom = c + (d - c) * sx;
    return top + (bottom - top) * sy;
}
float fbm(std::uint32_t seed, float x, float y) { // three octaves, 0..1
    return (noise(seed, x, y) * 4 + noise(seed + 1, x * 2.03f, y * 2.03f) * 2 + noise(seed + 2, x * 4.1f, y * 4.1f)) /
           7;
}

// Cells of a jittered grid: how far to the nearest border between two, and which cell it is.
struct Cells {
    float edge = 0;
    std::uint32_t id = 0;
};
Cells cells(std::uint32_t seed, float x, float y) {
    const int ix = floorOf(x), iy = floorOf(y);
    float first = 9, second = 9;
    Cells out;
    for (int j = -1; j <= 1; ++j)
        for (int i = -1; i <= 1; ++i) {
            const std::uint32_t h = hashOf(seed, ix + i, iy + j);
            const float dx = static_cast<float>(ix + i) + 0.15f + 0.7f * unitOf(h) - x;
            const float dy = static_cast<float>(iy + j) + 0.15f + 0.7f * unitOf(h >> 16) - y;
            const float d = std::sqrt(dx * dx + dy * dy);
            if (d < first) {
                second = first;
                first = d;
                out.id = h;
            } else if (d < second) {
                second = d;
            }
        }
    out.edge = second - first;
    return out;
}

struct Rgb {
    float r = 0, g = 0, b = 0;
};
constexpr Rgb rgb(std::uint32_t c) {
    return {static_cast<float>(c >> 16 & 255), static_cast<float>(c >> 8 & 255), static_cast<float>(c & 255)};
}
std::uint32_t packed(const Rgb& c) {
    const auto part = [](float v) { return static_cast<std::uint32_t>(std::clamp(v + 0.5f, 0.0f, 255.0f)); };
    return part(c.r) << 16 | part(c.g) << 8 | part(c.b);
}
Rgb mix(const Rgb& a, const Rgb& b, float k) {
    return {a.r + (b.r - a.r) * k, a.g + (b.g - a.g) * k, a.b + (b.b - a.b) * k};
}
Rgb lit(const Rgb& a, float k) { return {a.r * k, a.g * k, a.b * k}; }
float ramp(float from, float to, float v) { // 0 at `from`, 1 at `to`, smooth
    const float t = std::clamp((v - from) / (to - from), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

// How light a slope is, lit from the top left, for a height made of noise.
float relief(std::uint32_t seed, float x, float y, float step) {
    return fbm(seed, x, y) - fbm(seed, x + step, y + step);
}

Cells fieldAt(PaintLook look, std::uint32_t seed, float x, float y) {
    if (look == PaintLook::Ink) return cells(seed + 16, x / 46, y / 46);
    const float wx = x + 14 * noise(seed + 14, x / 50, y / 50), wy = y + 14 * noise(seed + 15, x / 50, y / 50);
    return cells(seed + 16, wx / 46, wy / 46);
}

// A place on painted ground: `amount` is how much of the terrain is there, 1 away from its borders.
struct Spot {
    std::uint32_t seed;
    float x, y, amount;
    float broad, fine; // noise: 0..1 over a wide stretch, and -0.5..0.5 from pixel to pixel
    float water = 1;   // 0 where a swamp's puddle is too small to draw
    Rgb base(std::uint32_t dark, std::uint32_t light, float grain) const {
        return lit(mix(rgb(dark), rgb(light), ramp(0.25f, 0.75f, broad)), 1 + fine * grain);
    }
};

Rgb grassGround(const Spot& s) {
    const std::uint32_t seed = s.seed;
    const float x = s.x, y = s.y;
    // Soft light and shade over a wide stretch, and short brush strokes that barely show.
    const float light = 1 + relief(seed + 13, x / 40, y / 40, 0.2f) * 0.42f;
    const float stroke = noise(seed + 32, (x + y * 0.3f) / 11, y / 4.5f) - 0.5f;
    return lit(s.base(0x6f8f45, 0x8fab58, 0.08f), light + stroke * 0.05f);
}

// Dry grass, greener here and there, with fine upright strokes in it.
Rgb savannaGround(const Spot& s) {
    const std::uint32_t seed = s.seed;
    const float x = s.x, y = s.y;
    const float green = ramp(0.46f, 0.72f, fbm(seed + 32, x / 62, y / 44));
    const float blades = noise(seed + 33, x / 1.7f, y / 4.5f) - 0.5f;
    return lit(mix(s.base(0xb39c57, 0xcab56b, 0.03f), rgb(0x98a052), green * 0.7f), 1 + blades * 0.07f);
}

// Meadow between the fields. The fields themselves are drawn over it as little pictures, each whole or not there.
Rgb farmlandGround(const Spot& s) {
    const float worn = ramp(0.5f, 0.75f, noise(s.seed + 14, s.x / 21, s.y / 21)) * s.amount;
    return mix(s.base(0x83974b, 0x9dac5c, 0.10f), rgb(0xb3a868), worn * 0.45f);
}

// How far a place is inside a swamp's water, in pixels, under 0 on land: round pools and winding channels. Toward the
// swamp's border the water shrinks as a whole, until there is none.
float swampWater(std::uint32_t seed, float x, float y, float amount) {
    constexpr float kDry = 0.36f;
    if (amount <= kDry) return -30;
    const float bend = noise(seed + 17, x / 31, y / 27) - 0.5f;
    const float wx = x + 26 * bend, wy = y * 1.4f - 22 * bend;          // flatter than wide, as seen from the side
    const float tx = wx * 0.8f + wy * 0.6f, ty = wy * 0.8f - wx * 0.6f; // turned, or the pools come out square
    const float pool = (noise(seed + 34, tx / 41, ty / 41) - 0.68f) * 34;
    const float less = ramp(0.85f, kDry, amount);
    const float channel = (0.035f - std::abs(noise(seed + 35, tx / 83, ty / 83) - 0.5f)) * 80 - 22 * less; // goes first
    const float near = std::max(0.0f, 1 - std::abs(pool - channel) / 4); // rounds the corners where they meet
    return std::max(pool, channel) + near * near - 11 * less;
}

Rgb swampGround(const Spot& s) {
    const std::uint32_t seed = s.seed;
    const float x = s.x, y = s.y;
    // Damp grass at the border, wet olive ground further in, dark around the water.
    const float wet = ramp(0.35f, 0.85f, s.amount);
    const Rgb damp = s.base(0x667f40, 0x7f9a50, 0.08f), mire = s.base(0x5c6c38, 0x768549, 0.10f);
    const float moss = noise(seed + 36, (x + y * 0.3f) / 13, y / 6) - 0.5f;
    Rgb ground = lit(mix(damp, mire, wet), 1 + moss * 0.12f);
    const float in = swampWater(seed, x, y, s.amount);
    if (in < -9) return ground;
    ground = lit(ground, 1 - 0.16f * ramp(-9, -1, in));
    if (in < -1.6f || s.water <= 0) return ground;
    // The bank throws a shadow on the water below it; the far side and the middle catch the light.
    const float slope = in < 5 ? in - swampWater(seed, x - 2.5f, y - 3.5f, s.amount) : 0;
    const float shine = 0.5f * ramp(1, 7, in) + 0.5f * ramp(0.42f, 0.75f, s.broad + moss * 0.35f);
    Rgb water = mix(rgb(0x3a5146), rgb(0x5e7d70), shine);
    water =
        lit(water, 1 - 0.20f * ramp(0.5f, 3, slope) * ramp(5, 1, in) + 0.16f * ramp(-0.5f, -3, slope) * ramp(5, 2, in));
    if (in > 2) return water;
    // In pixels again where the edge is shallow, so the bank is a thin line everywhere.
    const float gx = swampWater(seed, x + 1, y, s.amount) - in, gy = swampWater(seed, x, y + 1, s.amount) - in;
    const float steep = std::sqrt(gx * gx + gy * gy), edge = in / std::clamp(steep, 0.12f, 1.0f);
    const Rgb shore = mix(ground, rgb(0x333a22), 0.85f * ramp(-1.6f, -0.4f, edge));
    return mix(ground, mix(shore, water, ramp(0.2f, 1.4f, edge)), s.water);
}

// Calm sand; the dunes are little pictures.
Rgb desertGround(const Spot& s) {
    const float drift = relief(s.seed + 20, s.x / 75, s.y / 34, 0.22f);
    return lit(s.base(0xd6b877, 0xe4cc94, 0.03f), 1 + drift * 0.25f);
}

// Reddish earth, a little uneven.
Rgb badlandsGround(const Spot& s) {
    const float uneven = relief(s.seed + 21, s.x / 42, s.y / 26, 0.22f);
    return lit(s.base(0xa27354, 0xb98b66, 0.05f), 1 + uneven * 0.4f);
}

Rgb tundraGround(const Spot& s) {
    const std::uint32_t seed = s.seed;
    const float x = s.x, y = s.y;
    // Moss in the low places, pale lichen on the dry ones, both long and soft.
    const float lie = fbm(seed + 22, x / 62, y / 40);
    Rgb out = mix(s.base(0x7f8b69, 0x919b78, 0.07f), rgb(0x717f5c), ramp(0.52f, 0.72f, lie) * 0.75f);
    out = mix(out, rgb(0xaeac94), ramp(0.46f, 0.26f, lie) * 0.7f);
    // Old snow left in a few hollows; toward a border the patches shrink to nothing.
    const float old = fbm(seed + 32, (x + y * 0.7f) / 40, (y - x * 0.25f) / 17) + s.fine * 0.02f - 0.72f -
                      0.3f * ramp(0.95f, 0.6f, s.amount);
    if (old < -0.03f) return out;
    out = lit(out, 1 - 0.13f * ramp(-0.03f, 0.0f, old)); // wet ground around it
    return mix(out, mix(rgb(0xb9c7cc), rgb(0xdfe6e6), ramp(0.0f, 0.05f, old)), ramp(-0.005f, 0.03f, old));
}

Rgb snowGround(const Spot& s) {
    const std::uint32_t seed = s.seed;
    const float x = s.x, y = s.y;
    // Long low drifts across the wind: a lit back that rises slowly and a soft blue lee.
    const float wave = y / 38 - x / 150 + 1.9f * noise(seed + 23, x / 95, y / 70);
    const float drift = wave - std::floor(wave), there = ramp(0.35f, 0.65f, noise(seed + 35, x / 64, y / 34));
    const float lee = ramp(0.45f, 0.86f, drift) * ramp(1.0f, 0.88f, drift) * there;
    Rgb out = mix(s.base(0xe7eef3, 0xf5f7f7, 0.02f), rgb(0xc4d5e4), lee * 0.75f);
    return mix(out, rgb(0xd3dfe8), ramp(0.7f, 0.4f, s.amount) * 0.6f); // thin where it ends
}

// Crevasses: a few long cracks with side branches, wide in the middle and running out to nothing at their ends and
// before the border.
struct Crevasse {
    float half = 0, off = 99,
          side = 0; // half its width, how far from its middle line, and to which side (1: down right)
};
Crevasse crevasseAt(const Spot& s) {
    constexpr float kGap = 128;
    Crevasse best;
    const float open = ramp(0.78f, 0.97f, s.amount);
    if (open <= 0) return best;
    const int ix = floorOf(s.x / kGap - 0.5f), iy = floorOf(s.y / kGap - 0.5f);
    for (int j = iy; j <= iy + 1; ++j)
        for (int i = ix; i <= ix + 1; ++i) {
            const std::uint32_t h = hashOf(s.seed + 24, i, j);
            const auto roll = [h](int n) { return unitOf(hashOf(h, n, 5)); };
            if (roll(0) < 0.2f) continue;
            const float turn = 0.25f + (roll(1) - 0.5f) * 1.5f, cs = std::cos(turn), sn = std::sin(turn);
            const float dx = s.x - (static_cast<float>(i) + 0.32f + 0.36f * roll(2)) * kGap,
                        dy = s.y - (static_cast<float>(j) + 0.32f + 0.36f * roll(3)) * kGap;
            const float u = dx * cs + dy * sn, v = dy * cs - dx * sn; // along it and across
            const float len = 38 + 38 * roll(4);
            if (std::abs(u) > len + 4 || std::abs(v) > 40) continue;
            const float wide = (1.3f + 1.5f * roll(5)) * open;
            const auto stretch = [&](float ax, float ay, float bx, float by, float ha, float hb) {
                const float ex = bx - ax, ey = by - ay;
                const float t = std::clamp(((u - ax) * ex + (v - ay) * ey) / (ex * ex + ey * ey), 0.0f, 1.0f);
                const float ox = u - ax - ex * t, oy = v - ay - ey * t, off = std::sqrt(ox * ox + oy * oy);
                const float half = ha + (hb - ha) * t;
                if (off - half >= best.off - best.half) return;
                best = {half, off, (ox * cs - oy * sn) * 0.6f + (ox * sn + oy * cs) * 0.8f};
            };
            constexpr int kParts = 7;
            const auto across = [&](int n) { return (roll(10 + n) - 0.5f) * 13; };
            const auto thick = [&](int n) {
                const float t = static_cast<float>(n) / kParts;
                return wide * std::sqrt(4 * t * (1 - t));
            };
            const auto along = [&](int n) { return len * (2 * static_cast<float>(n) / kParts - 1); };
            for (int n = 0; n < kParts; ++n)
                stretch(along(n), across(n), along(n + 1), across(n + 1), thick(n), thick(n + 1));
            for (int b = 0; b < 2; ++b) { // side branches, one each way
                const int from = 2 + 2 * b + (roll(20 + b) < 0.5f ? 1 : 0);
                const float way = b == 0 ? 1.0f : -1.0f, reach = 11 + 11 * roll(22 + b);
                const float mx = along(from) + reach * 0.75f, my = across(from) + way * reach * 0.6f;
                stretch(along(from), across(from), mx, my, thick(from) * 0.6f, thick(from) * 0.4f);
                stretch(mx, my, mx + reach * 0.3f, my + way * reach * 0.8f, thick(from) * 0.4f, 0);
            }
        }
    return best;
}

Rgb iceGround(const Spot& s) {
    const std::uint32_t seed = s.seed;
    const float x = s.x, y = s.y;
    // Bare blue ice shows through in long soft stretches between the snowed-over ones.
    const float deep = fbm(seed + 36, x / 88 + y / 160, y / 42);
    Rgb out = mix(s.base(0xcfe1ea, 0xe4eff3, 0.025f), rgb(0xa5c9dc), ramp(0.48f, 0.74f, deep) * 0.8f);
    out = mix(out, rgb(0xb3d0de), ramp(0.7f, 0.4f, s.amount) * 0.6f); // the sheet's worn edge
    const Crevasse c = crevasseAt(s);
    if (c.off > c.half + 3) return out;
    const float there = ramp(0.1f, 0.7f, c.half); // so a crack ends thin, not faint and wide
    out = mix(out, rgb(0xf6fafb), ramp(c.half + 2.6f, c.half + 0.4f, c.off) * ramp(-0.2f, 0.8f, c.side) * there);
    const Rgb wall = mix(rgb(0x1f4c70), rgb(0x6da5c3), ramp(-0.5f, 1.0f, c.side / std::max(0.6f, c.half)));
    return mix(out, wall, std::clamp(c.half + 0.6f - c.off, 0.0f, 1.0f) * there);
}

// Ash over old flows of dark rock. Toward its border it's burnt earth, which goes better with whatever is next.
Rgb volcanicGround(const Spot& s) {
    const std::uint32_t seed = s.seed;
    const float x = s.x, y = s.y;
    const float flow = fbm(seed + 27, x / 44, y / 30);
    const Rgb ash = mix(s.base(0x4b4440, 0x625953, 0.14f), rgb(0x393331),
                        ramp(0.50f, 0.66f, flow) * 0.8f * ramp(0.6f, 0.9f, s.amount));
    const Rgb burnt = lit(rgb(0x6f5c43), 0.94f + 0.12f * s.broad + s.fine * 0.12f);
    return lit(mix(burnt, ash, ramp(0.34f, 0.74f, s.amount)),
               1 + (flow - noise(seed + 27, x / 44 + 0.14f, y / 30 + 0.14f)) * 0.18f);
}

// Dust, with the earth cracked only in a few stretches. The cracks thin out into nothing along the way.
Rgb wastelandGround(const Spot& s) {
    const std::uint32_t seed = s.seed;
    const float x = s.x, y = s.y;
    const float dust = fbm(seed + 28, x / 34, y / 22);
    Rgb c = lit(s.base(0x8a7d69, 0xa29580, 0.10f), 0.92f + 0.16f * dust);
    c = mix(rgb(0x90835f), c, ramp(0.35f, 0.8f, s.amount));
    const float dry = ramp(0.53f, 0.66f, noise(seed + 32, x / 58, y / 44)) * ramp(0.72f, 0.95f, s.amount);
    if (dry <= 0) return c;
    const float bend = noise(seed + 29, x / 12, y / 12);
    const Cells crack = cells(seed + 31, (x + 7 * bend) / 25, (y + 6 * (1 - bend)) / 19);
    const float wide = 0.08f * dry * ramp(0.44f, 0.62f, fbm(seed + 33, x / 24, y / 24));
    if (wide < 0.006f) return c;
    return lit(c, 1 - 0.38f * std::min(1.0f, wide / 0.05f) * ramp(wide, wide * 0.2f, crack.edge));
}

// The painted ground at a pixel.
Rgb paintedGround(Ground ground, std::uint32_t seed, float x, float y, float amount, float water = 1) {
    const Spot s{seed, x, y, amount, fbm(seed + 11, x / 90, y / 90), noise(seed + 12, x / 3.1f, y / 3.1f) - 0.5f,
                 water};
    switch (ground) {
    case Ground::Grass: return grassGround(s);
    case Ground::Forest: return s.base(0x55702f, 0x68853c, 0.16f);
    case Ground::PineForest: return s.base(0x4c6634, 0x5d773f, 0.16f);
    case Ground::MixedWoods: return s.base(0x506b32, 0x627e3d, 0.16f);
    case Ground::Jungle: return s.base(0x456b2f, 0x568038, 0.18f);
    case Ground::Savanna: return savannaGround(s);
    case Ground::Farmland: return farmlandGround(s);
    case Ground::Swamp: return swampGround(s);
    case Ground::Hills:
        return lit(s.base(0x7f9049, 0x9aa75a, 0.10f), 1 + relief(seed + 18, x / 40, y / 40, 0.25f) * 0.6f);
    case Ground::Rock:
        return lit(s.base(0x81795f, 0x9c9276, 0.14f), 1 + relief(seed + 19, x / 26, y / 26, 0.25f) * 0.9f);
    case Ground::Desert: return desertGround(s);
    case Ground::Badlands: return badlandsGround(s);
    case Ground::Tundra: return tundraGround(s);
    case Ground::Snow: return snowGround(s);
    case Ground::Ice: return iceGround(s);
    case Ground::Volcanic: return volcanicGround(s);
    case Ground::Wasteland: return wastelandGround(s);
    }
    return {};
}

constexpr std::uint32_t kInk = 0x3b2b1c;

// The parchment at a pixel, and what of a terrain is drawn as a texture instead of little pictures (0..1 ink).
Rgb parchment(std::uint32_t seed, float x, float y) {
    const float stain = fbm(seed + 41, x / 210, y / 210), grain = noise(seed + 42, x / 2.3f, y / 2.3f) - 0.5f;
    return lit(mix(rgb(0xdcc59a), rgb(0xf0dfb9), ramp(0.2f, 0.7f, stain)), 1 + grain * 0.045f);
}
Rgb inkTint(Ground ground) {
    static constexpr std::array<std::uint32_t, kGroundCount> kTints = {
        0xc9cf95, 0xa9b780, 0x93b07c, 0xe0c983, 0xdccb86, 0xa9ab83, 0xcfc48f, 0xbfb29a, 0xf0d79c,
        0xdca67c, 0xcfcdb4, 0xf6f1e4, 0xd5e2e2, 0xa8948a, 0xc4b196, 0xa1b282, 0xa5b481};
    return rgb(kTints[static_cast<std::size_t>(ground)]);
}
float inkTexture(Ground ground, std::uint32_t seed, float x, float y) {
    if (ground == Ground::Farmland) {
        const Cells field = fieldAt(PaintLook::Ink, seed, x, y);
        const float turn = unitOf(field.id >> 8) * 3.14159f;
        const float at = (x * std::cos(turn) + y * std::sin(turn)) / 7;
        const float row = std::abs(at - std::floor(at) - 0.5f) * 7;
        return std::max(0.75f * (1 - ramp(0.02f, 0.05f, field.edge)), 0.35f * (1 - ramp(0.3f, 1.1f, row)));
    }
    if (ground == Ground::Ice) return 0.5f * (1 - ramp(0.008f, 0.03f, cells(seed + 24, x / 70, y / 70).edge));
    if (ground == Ground::Wasteland) {
        const float wx = x + 6 * noise(seed + 29, x / 9, y / 9), wy = y + 6 * noise(seed + 30, x / 9, y / 9);
        return 0.55f * (1 - ramp(0.02f, 0.07f, cells(seed + 31, wx / 30, wy / 30).edge));
    }
    return 0;
}

// A piece of the map being drawn: the distance to the coast around it, and what covers each spot.
class Piece {
public:
    Piece(const WorldPaint& m, const PaintRect& r) : m_(m), r_(r) {
        // The data around the piece, as far as anything drawn on it can come from.
        c0_ = r.x / kPaintCell - kPad;
        r0_ = r.y / kPaintCell - kPad;
        w_ = (r.w + kPaintCell - 1) / kPaintCell + 2 * kPad + 2;
        h_ = (r.h + kPaintCell - 1) / kPaintCell + 2 * kPad + 2;
        measureCoast();
        for (int g = 0; g < kGroundCount; ++g)
            if (!m.covers[static_cast<std::size_t>(g)].empty() && covered(g)) {
                here_.push_back(g);
                spread(g);
            }
    }

    Canvas draw() {
        Canvas out(r_.w, r_.h);
        for (int y = 0; y < r_.h; ++y)
            for (int x = 0; x < r_.w; ++x) {
                const Rgb c = pixel(static_cast<float>(r_.x + x) + 0.5f, static_cast<float>(r_.y + y) + 0.5f);
                std::uint8_t* p = &out.px[(static_cast<std::size_t>(y) * static_cast<std::size_t>(r_.w) +
                                           static_cast<std::size_t>(x)) *
                                          4];
                p[0] = static_cast<std::uint8_t>(std::clamp(c.r + 0.5f, 0.0f, 255.0f));
                p[1] = static_cast<std::uint8_t>(std::clamp(c.g + 0.5f, 0.0f, 255.0f));
                p[2] = static_cast<std::uint8_t>(std::clamp(c.b + 0.5f, 0.0f, 255.0f));
            }
        drawMarks(out);
        return out;
    }

private:
    static constexpr int kPad = 46;       // cells
    static constexpr int kSpread = 8;     // cells, three times over
    static constexpr int kMarkReach = 48; // pixels a little picture can reach from its middle

    // The data at a spot in cells, smoothly between its values.
    static float sample(const std::vector<std::uint8_t>& data, int cols, int rows, float cx, float cy) {
        cx = std::clamp(cx - 0.5f, 0.0f, static_cast<float>(cols - 1));
        cy = std::clamp(cy - 0.5f, 0.0f, static_cast<float>(rows - 1));
        const int x = static_cast<int>(cx), y = static_cast<int>(cy);
        const int x1 = std::min(x + 1, cols - 1), y1 = std::min(y + 1, rows - 1);
        const float fx = cx - static_cast<float>(x), fy = cy - static_cast<float>(y);
        const auto v = [&](int a, int b) {
            return static_cast<float>(
                data[static_cast<std::size_t>(b) * static_cast<std::size_t>(cols) + static_cast<std::size_t>(a)]);
        };
        const float top = v(x, y) + (v(x1, y) - v(x, y)) * fx, bottom = v(x, y1) + (v(x1, y1) - v(x, y1)) * fx;
        return top + (bottom - top) * fy;
    }

    bool covered(int g) const {
        const auto& data = m_.covers[static_cast<std::size_t>(g)];
        for (int y = std::max(0, r0_); y < std::min(m_.rows, r0_ + h_); ++y)
            for (int x = std::max(0, c0_); x < std::min(m_.cols, c0_ + w_); ++x)
                if (data[static_cast<std::size_t>(y) * static_cast<std::size_t>(m_.cols) + static_cast<std::size_t>(x)])
                    return true;
        return false;
    }

    // Data around the piece, averaged over `reach` cells three times, which is close to a bell curve. Whole numbers
    // until the end, so that every piece gets exactly the same.
    std::vector<float> averaged(std::vector<std::uint64_t> v, int reach) const {
        const auto W = static_cast<std::size_t>(w_), H = static_cast<std::size_t>(h_);
        std::vector<std::uint64_t> line;
        const auto average = [&](std::size_t start, std::size_t step, std::size_t count) {
            line.resize(count);
            for (std::size_t i = 0; i < count; ++i) line[i] = v[start + i * step];
            const int n = static_cast<int>(count);
            const auto at = [&](int i) { return line[static_cast<std::size_t>(std::clamp(i, 0, n - 1))]; };
            std::uint64_t sum = 0;
            for (int i = -reach; i <= reach; ++i) sum += at(i);
            for (int i = 0; i < n; ++i) {
                v[start + static_cast<std::size_t>(i) * step] = sum;
                sum += at(i + reach + 1) - at(i - reach);
            }
        };
        float scale = 1 / 255.0f;
        for (int pass = 0; pass < 3 && reach > 0; ++pass) {
            for (std::size_t y = 0; y < H; ++y) average(y * W, 1, W);
            for (std::size_t x = 0; x < W; ++x) average(x, W, H);
            scale /= static_cast<float>((2 * reach + 1) * (2 * reach + 1));
        }
        std::vector<float> out(v.size());
        for (std::size_t i = 0; i < v.size(); ++i) out[i] = static_cast<float>(v[i]) * scale;
        return out;
    }

    // A terrain's cover around the piece, spread out so it fades into its neighbours whatever brush laid it.
    void spread(int g) {
        const auto& data = m_.covers[static_cast<std::size_t>(g)];
        std::vector<std::uint64_t> v;
        v.reserve(static_cast<std::size_t>(w_) * static_cast<std::size_t>(h_));
        for (int y = 0; y < h_; ++y)
            for (int x = 0; x < w_; ++x) {
                const int c = std::clamp(c0_ + x, 0, m_.cols - 1), r = std::clamp(r0_ + y, 0, m_.rows - 1);
                v.push_back(data[static_cast<std::size_t>(r) * static_cast<std::size_t>(m_.cols) +
                                 static_cast<std::size_t>(c)]);
            }
        const int reach = static_cast<int>(std::lround(std::clamp(m_.blend, 0.0, 1.0) * kSpread));
        auto& out = near_[static_cast<std::size_t>(g)];
        out = averaged(v, reach);
        if (reach == 0) return;
        // A small patch would fade away altogether, so its middle gets most of what it lost back.
        const std::vector<float> close = averaged(std::move(v), (reach + 2) / 3);
        for (std::size_t i = 0; i < out.size(); ++i) out[i] += close[i] * (close[i] - out[i]) * 0.4f;
    }

    // Squared distances along one line (Felzenszwalb and Huttenlocher), in cells.
    static void distanceLine(std::vector<float>& f, std::vector<float>& d, std::vector<int>& v, std::vector<float>& z) {
        const int n = static_cast<int>(f.size());
        int k = 0;
        const auto at = [](const std::vector<float>& a, int i) { return a[static_cast<std::size_t>(i)]; };
        v[0] = 0;
        z[0] = -1e9f;
        z[1] = 1e9f;
        const auto meet = [&](int q, int p) {
            return ((at(f, q) + static_cast<float>(q * q)) - (at(f, p) + static_cast<float>(p * p))) /
                   static_cast<float>(2 * q - 2 * p);
        };
        for (int q = 1; q < n; ++q) {
            float s = meet(q, v[static_cast<std::size_t>(k)]);
            while (k > 0 && s <= z[static_cast<std::size_t>(k)]) s = meet(q, v[static_cast<std::size_t>(--k)]);
            ++k;
            v[static_cast<std::size_t>(k)] = q;
            z[static_cast<std::size_t>(k)] = s;
            z[static_cast<std::size_t>(k) + 1] = 1e9f;
        }
        k = 0;
        for (int q = 0; q < n; ++q) {
            while (z[static_cast<std::size_t>(k) + 1] < static_cast<float>(q)) ++k;
            const int p = v[static_cast<std::size_t>(k)];
            d[static_cast<std::size_t>(q)] = static_cast<float>((q - p) * (q - p)) + at(f, p);
        }
    }

    std::vector<float> distances(const std::vector<std::uint8_t>& land, std::uint8_t to) const {
        const auto W = static_cast<std::size_t>(w_), H = static_cast<std::size_t>(h_);
        std::vector<float> out(W * H);
        for (std::size_t i = 0; i < out.size(); ++i) out[i] = land[i] == to ? 0.0f : 1e6f;
        std::vector<float> f, d;
        std::vector<int> v;
        std::vector<float> z;
        const auto size = [&](std::size_t n) {
            f.resize(n);
            d.resize(n);
            v.resize(n);
            z.resize(n + 1);
        };
        size(H);
        for (std::size_t x = 0; x < W; ++x) {
            for (std::size_t y = 0; y < H; ++y) f[y] = out[y * W + x];
            distanceLine(f, d, v, z);
            for (std::size_t y = 0; y < H; ++y) out[y * W + x] = d[y];
        }
        size(W);
        for (std::size_t y = 0; y < H; ++y) {
            std::copy_n(out.begin() + static_cast<std::ptrdiff_t>(y * W), W, f.begin());
            distanceLine(f, d, v, z);
            for (std::size_t x = 0; x < W; ++x) out[y * W + x] = std::sqrt(d[x]);
        }
        return out;
    }

    // How far each cell is from the coast, in pixels: over 0 on land.
    void measureCoast() {
        const auto W = static_cast<std::size_t>(w_), H = static_cast<std::size_t>(h_);
        std::vector<std::uint8_t> land(W * H);
        const float reach = static_cast<float>(m_.rough) * 44;
        for (int y = 0; y < h_; ++y)
            for (int x = 0; x < w_; ++x) {
                const float cx = static_cast<float>(c0_ + x) + 0.5f, cy = static_cast<float>(r0_ + y) + 0.5f;
                float wx = 0, wy = 0;
                if (reach > 0) {
                    wx = (fbm(m_.seed + 51, cx / 22, cy / 22) - 0.5f) * reach +
                         (noise(m_.seed + 55, cx / 4, cy / 4) - 0.5f) * reach * 0.3f;
                    wy = (fbm(m_.seed + 61, cx / 22, cy / 22) - 0.5f) * reach +
                         (noise(m_.seed + 65, cx / 4, cy / 4) - 0.5f) * reach * 0.3f;
                }
                land[static_cast<std::size_t>(y) * W + static_cast<std::size_t>(x)] =
                    sample(m_.land, m_.cols, m_.rows, cx + wx, cy + wy) >= 128;
            }
        const std::vector<float> toSea = distances(land, 0), toLand = distances(land, 1);
        std::vector<float> raw(W * H);
        for (std::size_t i = 0; i < raw.size(); ++i)
            raw[i] = std::clamp(land[i] ? toSea[i] - 0.5f : 0.5f - toLand[i], -20.0f, 20.0f) * kCell;
        coast_ = raw; // smoothed, so the coast isn't made of little squares
        for (std::size_t y = 1; y + 1 < H; ++y)
            for (std::size_t x = 1; x + 1 < W; ++x) {
                const std::size_t i = y * W + x;
                coast_[i] = (raw[i] * 4 + (raw[i - 1] + raw[i + 1] + raw[i - W] + raw[i + W]) * 2 + raw[i - W - 1] +
                             raw[i - W + 1] + raw[i + W - 1] + raw[i + W + 1]) /
                            16;
            }
    }

    float coastAt(float x, float y) const { return around(coast_, x, y); }

    // A value of the cells around the piece at a pixel, smoothly between them.
    // Which cell and how far into it come from the place on the map, not in the piece, or rounding would differ
    // between pieces.
    float around(const std::vector<float>& v, float x, float y) const {
        const float cx = x / kCell - 0.5f, cy = y / kCell - 0.5f;
        const int ix = floorOf(cx), iy = floorOf(cy);
        const float fx = cx - static_cast<float>(ix), fy = cy - static_cast<float>(iy);
        const auto W = static_cast<std::size_t>(w_);
        const std::size_t i = static_cast<std::size_t>(iy - r0_) * W + static_cast<std::size_t>(ix - c0_);
        const float top = v[i] + (v[i + 1] - v[i]) * fx, bottom = v[i + W] + (v[i + W + 1] - v[i + W]) * fx;
        return top + (bottom - top) * fy;
    }

    // How painted terrains give way at a border, when fading alone won't do. Each gets its smooth amount there (0..1)
    // and the weight it would have, and returns the weight to use: the highest weights at a place are what shows.
    float grassBorder(float /*amount*/, float w, float /*x*/, float /*y*/) const { return w; }
    float savannaBorder(float /*amount*/, float w, float /*x*/, float /*y*/) const { return w; }
    float farmlandBorder(float /*amount*/, float w, float /*x*/, float /*y*/) const { return w; }
    // Swamp water keeps away from the sea, so the beach never crosses it.
    float inland(float x, float y) const { return ramp(6, 34, coastAt(x, y)); }
    float swampAt(float x, float y) const { // the smooth amount of swamp, as `weightsAt` has it
        const auto& near = near_[static_cast<std::size_t>(Ground::Swamp)];
        return near.empty() ? 0
                            : around(near, x + (fbm(m_.seed + 71, x / 46, y / 46) - 0.5f) * 44,
                                     y + (fbm(m_.seed + 81, x / 46, y / 46) - 0.5f) * 44);
    }
    float waterAt(float x, float y) const { return swampWater(m_.seed, x, y, swampAt(x, y) * inland(x, y)); }
    // 0 where the water around a place is only a leftover puddle, 1 for a real pool. `in`: the water at the place.
    float poolStands(float x, float y, float in) const {
        if (in < -1.8f || in > 0.9f) return 1;
        float deepest = in;
        for (const float far : {2.5f, 5.0f})
            for (int i = 0; i < 8; ++i) {
                const float turn = 0.7854f * static_cast<float>(i);
                deepest = std::max(deepest, waterAt(x + far * std::cos(turn), y + far * std::sin(turn)));
                if (deepest > 0.9f) return 1;
            }
        return ramp(0.4f, 0.9f, deepest);
    }
    float swampBorder(float amount, float w, float x, float y) const { // its water is whole, never half see-through
        if (amount >= 0.99f) return w;
        const float in = swampWater(m_.seed, x, y, amount * inland(x, y));
        return in < -1.8f ? w : w + ramp(-1.8f, -0.8f, in) * poolStands(x, y, in);
    }
    float desertBorder(float /*amount*/, float w, float /*x*/, float /*y*/) const { // blown sand fades out slowly
        return w + (0.5f - w) * 0.2f * static_cast<float>(std::clamp(m_.blend, 0.0, 1.0));
    }
    float badlandsBorder(float /*amount*/, float w, float /*x*/, float /*y*/) const { return w; }
    float tundraBorder(float /*amount*/, float w, float /*x*/, float /*y*/) const { return w; }
    // Snow and ice lie or don't lie: whole patches with a short soft edge, not a haze over the ground. `other`: the one
    // of the two it may lie beside; the ground gives way to both together, and between them they fade.
    float coldBorder(float amount, float w, float x, float y, Ground other) const {
        if (amount >= 0.99f) return std::max(w, 1.8f);
        const auto& beside = near_[static_cast<std::size_t>(other)];
        const float also = beside.empty() ? 0 : around(beside, x + wander(71, x, y), y + wander(81, x, y));
        const auto blend = static_cast<float>(std::clamp(m_.blend, 0.0, 1.0));
        const float most = ramp(0.75f, 1, blend); // with the widest blending the patches scatter farther
        // Of about 10 to 30 pixels, turned different ways so they don't follow the picture's sides.
        const float patch = noise(m_.seed + 33, (x + y * 0.5f) / 27, (y - x * 0.4f) / 21) * 0.6f +
                            noise(m_.seed + 34, (x - y * 0.6f) / 12, (y + x * 0.5f) / 10) * 0.4f;
        const float spread = (ramp(0.2f + 0.1f * most, 0.8f - 0.1f * most, patch) - 0.5f) * (0.8f + 1.1f * most);
        const float over = (amount + also + spread - 0.5f) * 2.2f;
        const float own = (amount - also + (other == Ground::Ice ? spread : -spread) * ramp(0, 0.25f, also)) * 1.2f;
        const float there = 0.5f + std::clamp(over, -1.3f, 1.3f) + (also > 0 ? std::min(0.0f, own) : 0.0f);
        return w + (there - w) * std::min(1.0f, blend * 2);
    }
    // How far a border has wandered at a spot, as in weightsAt.
    float wander(std::uint32_t salt, float x, float y) const {
        return (fbm(m_.seed + salt, x / 46, y / 46) - 0.5f) * 44;
    }
    float snowBorder(float amount, float w, float x, float y) const { return coldBorder(amount, w, x, y, Ground::Ice); }
    float iceBorder(float amount, float w, float x, float y) const { return coldBorder(amount, w, x, y, Ground::Snow); }
    float volcanicBorder(float /*amount*/, float w, float /*x*/, float /*y*/) const { // ash fades out slowly
        return w + (0.5f - w) * 0.35f * static_cast<float>(std::clamp(m_.blend, 0.0, 1.0));
    }
    float wastelandBorder(float /*amount*/, float w, float /*x*/, float /*y*/) const { // dust fades out slowly
        return w + (0.5f - w) * 0.35f * static_cast<float>(std::clamp(m_.blend, 0.0, 1.0));
    }
    float ownBorder(Ground ground, float amount, float w, float x, float y) const {
        switch (ground) {
        case Ground::Grass: return grassBorder(amount, w, x, y);
        case Ground::Savanna: return savannaBorder(amount, w, x, y);
        case Ground::Farmland: return farmlandBorder(amount, w, x, y);
        case Ground::Swamp: return swampBorder(amount, w, x, y);
        case Ground::Desert: return desertBorder(amount, w, x, y);
        case Ground::Badlands: return badlandsBorder(amount, w, x, y);
        case Ground::Tundra: return tundraBorder(amount, w, x, y);
        case Ground::Snow: return snowBorder(amount, w, x, y);
        case Ground::Ice: return iceBorder(amount, w, x, y);
        case Ground::Volcanic: return volcanicBorder(amount, w, x, y);
        case Ground::Wasteland: return wastelandBorder(amount, w, x, y);
        default: return w;
        }
    }

    // How much of each terrain is at a spot. Borders wander a little, so a brush's edge doesn't show.
    using Weights = std::array<float, kGroundCount>;
    // `plain` is without that: a smooth fade, for how thick trees and rocks stand.
    void weightsAt(float x, float y, Weights& out, Weights& plain) const {
        plain.fill(0);
        const float wx = x + (fbm(m_.seed + 71, x / 46, y / 46) - 0.5f) * 44,
                    wy = y + (fbm(m_.seed + 81, x / 46, y / 46) - 0.5f) * 44;
        float all = 0;
        for (const int g : here_) {
            const auto i = static_cast<std::size_t>(g);
            if (g != 0) all += plain[i] = around(near_[i], wx, wy);
        }
        plain[0] = std::max(0.0f, 1 - all);
        const auto blend = static_cast<float>(std::clamp(m_.blend, 0.0, 1.0));
        const float band = 0.16f + 0.7f * blend;
        float best = 0;
        for (std::size_t i = 0; i < out.size(); ++i) {
            if (plain[i] <= 0.01f) {
                out[i] = 0;
                continue;
            }
            // Broad and fine patches of one reach into the other before it gives way.
            const auto salt = static_cast<std::uint32_t>(i);
            float w = plain[i] + (noise(m_.seed + 91 + salt, x / 7, y / 7) - 0.5f) * 0.25f;
            if (blend > 0) w += (noise(m_.seed + 121 + salt, x / 24, y / 24) - 0.5f) * 0.4f * blend;
            if (m_.look == PaintLook::Painted)
                w = ownBorder(static_cast<Ground>(i), plain[i], w, x, y);
            else if (i == static_cast<std::size_t>(Ground::Farmland) && plain[i] < 0.99f) // field by field
                w += (unitOf(fieldAt(m_.look, m_.seed, x, y).id >> 3) - 0.5f) * 0.7f * blend;
            out[i] = std::max(0.001f, w);
            best = std::max(best, out[i]);
        }
        float sum = 0;
        for (auto& w : out) {
            w = w > 0 ? std::max(0.0f, w - best + band) : 0;
            sum += w *= w;
        }
        for (auto& w : out) w /= sum;
    }

    Rgb pixel(float x, float y) const {
        const bool ink = m_.look == PaintLook::Ink;
        const float shore = coastAt(x, y) + (noise(m_.seed + 95, x / 6, y / 6) - 0.5f) * 5 *
                                                static_cast<float>(std::min(1.0, m_.rough * 2));
        Rgb out;
        if (shore < 1) out = sea(x, y, shore);
        if (shore > -1) {
            const float k = std::clamp(shore + 0.5f, 0.0f, 1.0f);
            const Rgb ground = land(x, y, shore);
            out = shore < 1 ? mix(out, ground, k) : ground;
        }
        // The shoreline itself.
        const float line = ink ? 1.7f : 1.4f;
        const float dark = std::clamp(line + 0.5f - std::abs(shore), 0.0f, 1.0f);
        return mix(out, ink ? rgb(kInk) : rgb(0x3a3c2c), dark * (ink ? 0.92f : 0.7f));
    }

    Rgb land(float x, float y, float shore) const {
        Weights w;
        Weights plain;
        weightsAt(x, y, w, plain);
        Rgb out;
        float drawn = 0;
        if (m_.look == PaintLook::Ink) {
            for (std::size_t i = 0; i < w.size(); ++i) {
                if (w[i] <= 0) continue;
                const Rgb tint = inkTint(static_cast<Ground>(i));
                out = {out.r + tint.r * w[i], out.g + tint.g * w[i], out.b + tint.b * w[i]};
                drawn += inkTexture(static_cast<Ground>(i), m_.seed, x, y) * w[i];
            }
            return mix(mix(parchment(m_.seed, x, y), out, 0.42f), rgb(kInk), drawn);
        }
        for (std::size_t i = 0; i < w.size(); ++i) {
            if (w[i] <= 0) continue;
            float amount = plain[i], water = 1;
            if (i == static_cast<std::size_t>(Ground::Swamp)) {
                amount *= inland(x, y);
                water = poolStands(x, y, swampWater(m_.seed, x, y, amount));
            }
            const Rgb c = paintedGround(static_cast<Ground>(i), m_.seed, x, y, amount, water);
            out = {out.r + c.r * w[i], out.g + c.g * w[i], out.b + c.b * w[i]};
        }
        const float cold = w[static_cast<std::size_t>(Ground::Snow)] + w[static_cast<std::size_t>(Ground::Ice)];
        return mix(out, rgb(0xdcc794), (1 - ramp(3, 10, shore)) * 0.7f * (1 - std::min(1.0f, cold))); // a thin beach
    }

    Rgb sea(float x, float y, float shore) const {
        const float out = -shore; // pixels from the coast
        const bool ink = m_.look == PaintLook::Ink;
        const float swell = fbm(m_.seed + 96, x / 130, y / 90);
        Rgb c =
            ink ? mix(parchment(m_.seed, x, y), rgb(0x9fb3ab), 0.42f + swell * 0.12f)
                : lit(mix(rgb(0x2a5674), rgb(0x34688a), swell), 1 + (noise(m_.seed + 97, x / 9, y / 3) - 0.5f) * 0.03f);
        if (m_.coast == CoastStyle::Glow) {
            const float glow = std::exp(-out / (ink ? 22.0f : 26.0f));
            c = ink ? mix(c, rgb(0x6f847c), glow * 0.7f) : mix(c, rgb(0x7fc4c4), glow * 0.85f);
        } else if (m_.coast == CoastStyle::Ripples) {
            const float wander = (noise(m_.seed + 98, x / 24, y / 24) - 0.5f) * 3;
            float line = 0, at = 8, gap = 9;
            for (int i = 0; i < 4; ++i) {
                const float d = std::abs(out + wander - at);
                line = std::max(line, std::clamp(1.4f - d, 0.0f, 1.0f) * (0.85f - 0.18f * static_cast<float>(i)));
                at += gap;
                gap += 3;
            }
            if (!ink) c = mix(c, rgb(0x4f8fa6), std::exp(-out / 34) * 0.6f);
            c = mix(c, ink ? rgb(kInk) : rgb(0xc4e4e6), line * (ink ? 0.8f : 0.7f));
        }
        return c;
    }

    // ---- Little pictures: trees, hills, tufts ------------------------------------------------------

    struct Mark {
        float x, y;
        Ground ground;
        std::uint32_t h;
        float size; // 1 for its full size
    };
    static bool isWoods(Ground g) {
        return g == Ground::Forest || g == Ground::PineForest || g == Ground::MixedWoods || g == Ground::Jungle;
    }
    // More chances from one spot's number, each its own.
    static float rollOf(std::uint32_t h, int which) { return unitOf(hashOf(h, which, 77)); }
    static constexpr float kFieldGap = 5; // farmland's spots; a few of them draw the fields
    // How far apart a terrain's little pictures are, and how many of the spots have one.
    static std::pair<float, float> spacing(Ground ground, bool ink) {
        switch (ground) {
        case Ground::Grass: return ink ? std::pair{58.0f, 0.55f} : std::pair{22.0f, 0.75f};
        case Ground::Forest: return ink ? std::pair{21.0f, 1.0f} : std::pair{13.0f, 1.0f};
        case Ground::PineForest: return ink ? std::pair{15.0f, 1.0f} : std::pair{13.0f, 1.0f};
        case Ground::MixedWoods: return ink ? std::pair{17.0f, 1.0f} : std::pair{13.0f, 1.0f};
        case Ground::Jungle: return ink ? std::pair{17.0f, 1.0f} : std::pair{12.0f, 1.0f};
        case Ground::Savanna: return ink ? std::pair{44.0f, 0.75f} : std::pair{25.0f, 0.75f};
        case Ground::Farmland: return ink ? std::pair{0.0f, 0.0f} : std::pair{kFieldGap, 1.0f};
        case Ground::Swamp: return ink ? std::pair{30.0f, 0.8f} : std::pair{13.0f, 0.9f};
        case Ground::Hills: return ink ? std::pair{36.0f, 0.9f} : std::pair{29.0f, 0.95f};
        case Ground::Rock: return ink ? std::pair{30.0f, 0.95f} : std::pair{24.0f, 0.95f};
        case Ground::Desert: return ink ? std::pair{15.0f, 0.9f} : std::pair{34.0f, 0.8f};
        case Ground::Badlands: return ink ? std::pair{44.0f, 0.85f} : std::pair{31.0f, 0.75f};
        case Ground::Tundra: return ink ? std::pair{24.0f, 0.75f} : std::pair{23.0f, 0.62f};
        case Ground::Snow: return ink ? std::pair{38.0f, 0.6f} : std::pair{24.0f, 0.8f};
        case Ground::Ice: return ink ? std::pair{0.0f, 0.0f} : std::pair{34.0f, 0.8f};
        case Ground::Volcanic: return ink ? std::pair{46.0f, 0.85f} : std::pair{25.0f, 0.78f};
        case Ground::Wasteland: return ink ? std::pair{0.0f, 0.0f} : std::pair{28.0f, 0.64f};
        default: return {0.0f, 0.0f};
        }
    }

    void drawMarks(Canvas& out) const {
        const bool ink = m_.look == PaintLook::Ink;
        std::vector<Mark> marks;
        std::vector<int> grounds = here_;
        if (std::find(grounds.begin(), grounds.end(), 0) == grounds.end()) grounds.push_back(0);
        for (const int g : grounds) {
            const auto ground = static_cast<Ground>(g);
            const auto [gap, chance] = spacing(ground, ink);
            if (gap <= 0) continue;
            const auto cell = [gap = gap](int v) { return floorOf(static_cast<float>(v) / gap); };
            for (int j = cell(r_.y - kMarkReach) - 1; j <= cell(r_.y + r_.h + kMarkReach); ++j)
                for (int i = cell(r_.x - kMarkReach) - 1; i <= cell(r_.x + r_.w + kMarkReach); ++i) {
                    const std::uint32_t h = hashOf(m_.seed + 200 + static_cast<std::uint32_t>(g), i, j);
                    if (unitOf(h * 2654435761u >> 8) >= chance) continue;
                    // Every second row is moved over by half, so they don't line up. Painted woods stand anyhow.
                    const bool wide =
                        !ink && (ground == Ground::Rock || ground == Ground::Hills || ground == Ground::Savanna ||
                                 ground == Ground::Desert || ground == Ground::Badlands || ground == Ground::Volcanic ||
                                 ground == Ground::Wasteland);
                    const bool cold =
                        !ink && (ground == Ground::Tundra || ground == Ground::Snow || ground == Ground::Ice);
                    const bool woods = !ink && isWoods(ground);
                    const float loose = woods || wide || cold ? 1.0f : 0.6f, from = (1 - loose) / 2;
                    const float x = (static_cast<float>(i) + from + loose * unitOf(h) + (j & 1 ? 0.5f : 0.0f)) * gap;
                    const float y = (static_cast<float>(j) + from + loose * unitOf(h >> 16)) * gap;
                    if (woods && fbm(m_.seed + 131, x / 30, y / 30) < 0.22f + 0.09f * rollOf(h, 9)) continue; // a glade
                    if (x < static_cast<float>(r_.x - kMarkReach) || x > static_cast<float>(r_.x + r_.w + kMarkReach) ||
                        y < static_cast<float>(r_.y - kMarkReach) || y > static_cast<float>(r_.y + r_.h + kMarkReach))
                        continue;
                    if (x < 0 || y < 0 || x >= static_cast<float>(m_.width) || y >= static_cast<float>(m_.height))
                        continue;
                    if (coastAt(x, y) < (wide ? 22.0f : gap > 24 ? 14.0f : 9.0f)) continue;
                    Weights w;
                    Weights plain;
                    weightsAt(x, y, w, plain);
                    // Toward a border they get fewer and smaller.
                    const float thick = plain[static_cast<std::size_t>(g)];
                    const float some = static_cast<float>(std::clamp(m_.blend, 0.0, 1.0)) * 0.42f;
                    if (thick < 0.5f + (unitOf(h * 48271u >> 7) - 0.5f) * 2 * some) continue;
                    marks.push_back({x, y, ground, h, 0.6f + 0.4f * ramp(0.1f, 0.75f, thick)});
                }
        }
        std::sort(marks.begin(), marks.end(), [](const Mark& a, const Mark& b) { // the nearer ones over the farther
            return a.y != b.y ? a.y < b.y : a.x != b.x ? a.x < b.x : a.ground < b.ground;
        });
        for (const auto& k : marks)
            if (ink)
                inkMark(out, k);
            else
                paintedMark(out, k);
    }

    // Shapes, given on the map.
    void shape(Canvas& c, float x0, float y0, float x1, float y1, std::uint32_t color,
               const std::function<float(float, float)>& cover) const {
        const int ax = std::max(r_.x, floorOf(x0)), bx = std::min(r_.x + r_.w, floorOf(x1) + 1);
        const int ay = std::max(r_.y, floorOf(y0)), by = std::min(r_.y + r_.h, floorOf(y1) + 1);
        for (int y = ay; y < by; ++y)
            for (int x = ax; x < bx; ++x) {
                const float a = cover(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f);
                if (a > 0) c.blend(x - r_.x, y - r_.y, color, a);
            }
    }
    void line(Canvas& c, float x0, float y0, float x1, float y1, float width, std::uint32_t color, float a) const {
        const float dx = x1 - x0, dy = y1 - y0, len = std::max(0.0001f, dx * dx + dy * dy), r = width / 2 + 1;
        shape(c, std::min(x0, x1) - r, std::min(y0, y1) - r, std::max(x0, x1) + r, std::max(y0, y1) + r, color,
              [&](float x, float y) {
                  const float t = std::clamp(((x - x0) * dx + (y - y0) * dy) / len, 0.0f, 1.0f);
                  const float ex = x - x0 - dx * t, ey = y - y0 - dy * t;
                  return a * std::clamp(width / 2 + 0.5f - std::sqrt(ex * ex + ey * ey), 0.0f, 1.0f);
              });
    }
    // `soft`: fades from the middle.
    void oval(Canvas& c, float cx, float cy, float rx, float ry, std::uint32_t color, float a,
              bool soft = false) const {
        shape(c, cx - rx - 1, cy - ry - 1, cx + rx + 1, cy + ry + 1, color, [&](float x, float y) {
            const float ex = (x - cx) / rx, ey = (y - cy) / ry, d = std::sqrt(ex * ex + ey * ey);
            return soft ? a * ramp(1, 0, d) : a * std::clamp((1 - d) * std::min(rx, ry) + 0.5f, 0.0f, 1.0f);
        });
    }
    // The part of a triangle's height from its foot at y to its top.
    void triangle(Canvas& c, float x0, float x1, float topX, float topY, float foot, std::uint32_t color,
                  float a) const {
        shape(c, std::min(x0, topX) - 1, topY - 1, std::max(x1, topX) + 1, foot + 1, color, [&](float x, float y) {
            const float t = (y - topY) / (foot - topY);
            if (t < 0 || t > 1) return 0.0f;
            const float l = topX + (x0 - topX) * t, r = topX + (x1 - topX) * t;
            return a * std::clamp(std::min(x - l, r - x) + 0.5f, 0.0f, 1.0f);
        });
    }

    // Each pixel of a shape with its own shade of one color: `look` gives how much it covers and how light it is.
    void shaded(Canvas& c, float x0, float y0, float x1, float y1, std::uint32_t color,
                const std::function<std::pair<float, float>(float, float)>& look) const {
        const int ax = std::max(r_.x, floorOf(x0)), bx = std::min(r_.x + r_.w, floorOf(x1) + 1);
        const int ay = std::max(r_.y, floorOf(y0)), by = std::min(r_.y + r_.h, floorOf(y1) + 1);
        for (int y = ay; y < by; ++y)
            for (int x = ax; x < bx; ++x) {
                const auto [a, light] = look(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f);
                if (a > 0) c.blend(x - r_.x, y - r_.y, shade(color, std::clamp(light, 0.28f, 1.5f)), a);
            }
    }

    // How painted trees are drawn: standing up, seen from the side, with a thin dark edge around each shape, lit from
    // the top left. They stand on (x, y).
    static constexpr float kEdgeLight = 0.36f;
    void footShadow(Canvas& c, float x, float y, float w) const {
        oval(c, x + w * 0.55f, y + 0.4f, w * 1.25f, std::max(1.8f, w * 0.38f), 0x1c2410, 0.5f, true);
    }
    void trunk(Canvas& c, float x, float y, float height, float width) const {
        line(c, x, y, x, y - height, width + 1.5f, 0x2c2114, 0.95f);
        line(c, x - 0.3f, y - 0.3f, x - 0.3f, y - height, width, 0x7a5c3a, 1);
    }

    // A mass of leaves around (x, y). `egg`: how much narrower its top is. `ragged`: how uneven its edge.
    void foliage(Canvas& c, float x, float y, float rx, float ry, std::uint32_t leaf, std::uint32_t h, float ragged,
                 float egg = 0) const {
        shaded(c, x - rx * 1.4f, y - ry * 1.35f, x + rx * 1.4f, y + ry * 1.35f, leaf, [&](float px, float py) {
            const float dy = (py - y) / ry;
            const float dx = (px - x) / rx / std::max(0.4f, 1 + egg * 0.4f * std::min(dy, 0.6f));
            const float d = std::sqrt(dx * dx + dy * dy) + 0.001f, ax = dx / d, ay = dy / d;
            const float edge = 0.98f + ragged * (noise(h, 9 + ax * 1.7f, 9 + ay * 1.7f) - 0.5f) +
                               0.2f * (noise(h + 1, 9 + ax * 4.2f, 9 + ay * 4.2f) - 0.5f);
            const float inside = (edge - d) * std::min(rx, ry); // pixels from the edge
            const float a = std::clamp(inside + 0.5f, 0.0f, 1.0f);
            if (a <= 0) return std::pair{0.0f, 0.0f};
            // Tufts of leaves, each with a lit top and a dark foot.
            const Cells tuft = cells(h + 3, px / 4.4f, py / 3.8f),
                        over = cells(h + 3, (px - 0.6f) / 4.4f, (py - 1.2f) / 3.8f);
            const float crease = 1 - ramp(0.04f, 0.3f, tuft.edge), foot = tuft.id != over.id ? 0.13f : 0.0f;
            const float side = dx * 0.72f + dy * 0.62f; // away from the light
            const float light = 1.06f - 0.34f * side - 0.28f * ramp(0.15f, 0.9f, side) - 0.12f * crease + foot +
                                0.12f * (unitOf(tuft.id >> 6) - 0.5f);
            return std::pair{a, kEdgeLight + (light - kEdgeLight) * ramp(0.5f, 1.7f, inside)};
        });
    }

    // The greens stay close together, so a wood reads as one; what differs is the trees' shapes and sizes.
    std::uint32_t leafOf(const Mark& k, std::uint32_t dark, std::uint32_t light, std::uint32_t rare) const {
        const float patch = fbm(m_.seed + 38, k.x / 80, k.y / 80) + (rollOf(k.h, 4) - 0.5f) * 0.5f;
        Rgb tone = mix(rgb(dark), rgb(light), ramp(0.2f, 0.85f, patch));
        if (rollOf(k.h, 5) < 0.05f) tone = mix(tone, rgb(rare), 0.35f);
        return packed(lit(tone, 0.92f + 0.16f * rollOf(k.h, 6)));
    }

    void bush(Canvas& c, float x, float y, float w, std::uint32_t leaf, std::uint32_t h) const {
        footShadow(c, x, y, w);
        foliage(c, x, y - w * 0.55f, w, w * 0.68f, leaf, h, 0.35f);
    }

    void leafyTree(Canvas& c, const Mark& k) const {
        const float a = rollOf(k.h, 2), b = rollOf(k.h, 3), x = k.x, y = k.y, s = k.size;
        const std::uint32_t leaf = leafOf(k, 0x4d6a2d, 0x768636, 0xa98f3c);
        // Bushes stand mostly where the wood ends.
        float kind = rollOf(k.h, 1) - (s < 0.9f ? 0.35f : 0.12f);
        if (kind < 0) {
            bush(c, x, y, (3.6f + 1.8f * a) * s, shade(leaf, 0.92), k.h);
            if (b > 0.4f) bush(c, x + 5.5f * s, y + 1.6f, (2.8f + 1.4f * b) * s, leaf, k.h + 5);
            return;
        }
        kind = rollOf(k.h, 12);
        if (kind < 0.40f) { // egg-shaped
            const float rx = (5.6f + 2.0f * a) * s, ry = (7.6f + 3.2f * b) * s, stem = (3.0f + 1.6f * a) * s;
            footShadow(c, x, y, rx);
            trunk(c, x, y, stem + 2, 1.7f);
            foliage(c, x, y - stem - ry * 0.85f, rx, ry, leaf, k.h, 0.22f, 0.8f);
        } else if (kind < 0.68f) { // round
            const float rx = (6.4f + 2.4f * a) * s, ry = rx * (0.82f + 0.16f * b), stem = (3.4f + 1.6f * b) * s;
            footShadow(c, x, y, rx);
            trunk(c, x, y, stem + 2, 1.9f);
            foliage(c, x, y - stem - ry * 0.8f, rx, ry, leaf, k.h, 0.32f);
        } else if (kind < 0.88f) { // an old one: boughs beside and over each other
            const float r0 = (5.4f + 1.6f * a) * s, stem = (4.2f + 1.6f * b) * s, lean = b < 0.5f ? -1.0f : 1.0f;
            footShadow(c, x, y, r0 * 1.6f);
            trunk(c, x, y, stem + 4, 2.6f);
            const float top = y - stem - r0;
            foliage(c, x + lean * r0 * 0.85f, top + r0 * 0.15f, r0 * 0.95f, r0 * 0.76f, shade(leaf, 0.93), k.h + 1,
                    0.32f);
            foliage(c, x - lean * r0 * 0.9f, top + r0 * 0.3f, r0 * 0.85f, r0 * 0.7f, shade(leaf, 0.97), k.h + 2, 0.32f);
            foliage(c, x - lean * r0 * 0.1f, top - r0 * 0.4f, r0 * 1.05f, r0 * 0.88f, shade(leaf, 1.05), k.h + 3,
                    0.32f);
        } else { // slender
            const float rx = (3.6f + 1.0f * a) * s, ry = (9.0f + 2.8f * b) * s, stem = 2.6f * s;
            footShadow(c, x, y, rx);
            trunk(c, x, y, stem + 2, 1.5f);
            foliage(c, x, y - stem - ry * 0.9f, rx, ry, shade(leaf, 0.93), k.h, 0.2f, 0.6f);
        }
    }

    // A conifer: hanging boughs in tiers that widen to the foot.
    void conifer(Canvas& c, const Mark& k) const {
        const float kind = rollOf(k.h, 1), a = rollOf(k.h, 2), b = rollOf(k.h, 3), x = k.x, y = k.y;
        const std::uint32_t leaf = leafOf(k, 0x3f5b30, 0x5f7239, 0x5b7f74);
        float w = 6.2f + 1.6f * a, h = 20 + 6 * b, tiers = 4.4f;
        if (kind < 0.22f) { // slim
            w = 4.6f + 1.0f * a;
            h = 21 + 7 * b;
            tiers = 5.6f;
        } else if (kind < 0.42f) { // broad
            w = 8.0f + 1.6f * a;
            h = 19 + 5 * b;
            tiers = 3.8f;
        } else if (kind < 0.60f) { // young
            w = 4.0f + 1.2f * a;
            h = 10 + 4 * b;
            tiers = 2.9f;
        }
        w *= k.size;
        h *= k.size;
        const float lop = (rollOf(k.h, 9) - 0.5f) * 0.3f, lean = (rollOf(k.h, 8) - 0.5f) * 1.6f;
        footShadow(c, x, y, w);
        trunk(c, x, y, 4, 1.7f);
        const float foot = y - 2.4f * k.size, top = foot - h;
        // How far inside the tree a spot is, in pixels, and how far down its tier.
        const auto at = [&](float px, float py) {
            const float t = (py - top) / h, dx = px - x - lean * (1 - t), out = std::abs(dx) / w;
            const float step = std::max(0.0f, t * tiers - 0.35f * out), tier = step - std::floor(step);
            const float grown = (std::floor(step) + 0.35f + 0.65f * tier) / tiers; // each tier starts narrower again
            const float half = w * (dx < 0 ? 1 - lop : 1 + lop) * std::min(1.06f, grown * 1.04f) +
                               (noise(k.h, py / 1.5f, dx < 0 ? 0.0f : 5.0f) - 0.5f) * 2.2f;
            return std::pair{std::min({half - std::abs(dx), (py - top) * 0.6f, foot + 1.6f - 1.4f * (1 - out) - py}),
                             tier};
        };
        shaded(c, x - w * 1.4f - 2, top - 1, x + w * 1.4f + 2, foot + 3, leaf, [&](float px, float py) {
            const auto [inside, tier] = at(px, py);
            const float cover = std::clamp(inside + 0.5f, 0.0f, 1.0f);
            if (cover <= 0) return std::pair{0.0f, 0.0f};
            const float dx = (px - x) / w,
                        needles = noise(k.h + 9, (px + std::abs(px - x) * 0.4f) / 1.3f, py / 2.4f) - 0.5f;
            const float light = 1.12f - 0.34f * ramp(-0.35f, 0.5f, dx) - 0.42f * ramp(0.34f, 0.02f, tier) +
                                0.34f * needles + 0.14f * ramp(0.5f, 0.9f, tier);
            return std::pair{cover, kEdgeLight + (light - kEdgeLight) * ramp(0.4f, 1.5f, inside)};
        });
    }

    // A palm: a bent trunk with drooping fronds.
    void palm(Canvas& c, const Mark& k, std::uint32_t leaf) const {
        const float a = rollOf(k.h, 2), b = rollOf(k.h, 3), h = (13 + 7 * a) * k.size, r = (7.5f + 2.5f * b) * k.size;
        const float bend = (b - 0.5f) * 6, x = k.x, y = k.y, tx = x + bend, ty = y - h;
        footShadow(c, x, y, r * 0.6f);
        for (int pass = 0; pass < 2; ++pass) { // the dark edge, then the wood
            const float wide = pass == 0 ? 3.0f : 1.5f;
            const std::uint32_t color = pass == 0 ? 0x2c2114 : 0x8a6c44;
            line(c, x, y, x + bend * 0.35f, y - h * 0.55f, wide, color, 1);
            line(c, x + bend * 0.35f, y - h * 0.55f, tx, ty, wide, color, 1);
        }
        for (int pass = 0; pass < 2; ++pass)
            for (int i = 0; i < 8; ++i) {
                const float turn = 3.5f + 5.6f * static_cast<float>(i) / 7 + 0.3f * (rollOf(k.h, 20 + i) - 0.5f);
                const float len = r * (0.85f + 0.3f * rollOf(k.h, 30 + i));
                const float mx = tx + std::cos(turn) * len * 0.6f, my = ty + std::sin(turn) * len * 0.42f - 1.6f;
                const float ex = tx + std::cos(turn) * len, ey = my + len * (0.30f + 0.12f * std::abs(std::cos(turn)));
                const std::uint32_t color = pass == 0 ? shade(leaf, 0.36) : shade(leaf, 1.12 - 0.3 * std::cos(turn));
                line(c, tx, ty, mx, my, pass == 0 ? 3.8f : 2.2f, color, 1);
                line(c, mx, my, ex, ey, pass == 0 ? 3.0f : 1.5f, color, 1);
            }
    }

    // Rainforest: tall crowns close together, palms and undergrowth between.
    void jungleTree(Canvas& c, const Mark& k) const {
        const float kind = rollOf(k.h, 1), a = rollOf(k.h, 2), b = rollOf(k.h, 3), x = k.x, y = k.y, s = k.size;
        const std::uint32_t leaf = leafOf(k, 0x35682f, 0x6a8f34, 0xb0a83e);
        if (kind < 0.34f) {
            palm(c, k, shade(leaf, 1.12));
        } else if (kind < 0.52f) {
            bush(c, x, y, (4.2f + 2 * a) * s, leaf, k.h);
        } else if (kind < 0.72f) { // a giant: a bare stem under a wide, layered top
            const float rx = (8.5f + 2.5f * a) * s, stem = (11 + 4 * b) * s;
            footShadow(c, x, y, rx);
            trunk(c, x, y, stem + 2, 2.2f);
            foliage(c, x + rx * 0.3f, y - stem - 1, rx * 0.75f, rx * 0.42f, shade(leaf, 0.9), k.h + 1, 0.35f);
            foliage(c, x - rx * 0.1f, y - stem - rx * 0.4f, rx, rx * 0.52f, shade(leaf, 1.04), k.h + 2, 0.35f);
        } else {
            const float rx = (6.4f + 2.2f * a) * s, ry = rx * (0.85f + 0.3f * b), stem = 3.6f * s;
            footShadow(c, x, y, rx);
            trunk(c, x, y, stem + 2, 1.9f);
            foliage(c, x, y - stem - ry * 0.8f, rx, ry, leaf, k.h, 0.4f);
        }
    }

    // The savanna's tree: a flat top on a forked stem.
    void flatTree(Canvas& c, const Mark& k) const {
        const float a = rollOf(k.h, 2), b = rollOf(k.h, 3), w = (8.5f + 4 * a) * k.size, h = (9 + 4 * b) * k.size;
        const float x = k.x, y = k.y;
        const std::uint32_t leaf = leafOf(k, 0x6b7a33, 0x8f9440, 0xb0913c);
        footShadow(c, x, y, w * 0.9f);
        for (int pass = 0; pass < 2; ++pass) {
            const float wide = pass == 0 ? 3.0f : 1.5f;
            const std::uint32_t color = pass == 0 ? 0x2c2114 : 0x7a5c3a;
            line(c, x, y, x + 0.5f, y - h * 0.5f, wide, color, 1);
            line(c, x + 0.5f, y - h * 0.5f, x - w * 0.4f, y - h, wide * 0.8f, color, 1);
            line(c, x + 0.5f, y - h * 0.5f, x + w * 0.45f, y - h, wide * 0.8f, color, 1);
        }
        foliage(c, x + w * 0.3f, y - h, w * 0.68f, w * 0.24f, shade(leaf, 0.93), k.h, 0.3f);
        foliage(c, x - w * 0.12f, y - h - w * 0.14f, w * 0.9f, w * 0.28f, shade(leaf, 1.04), k.h + 1, 0.3f);
    }

    // A mountain: one to three peaks, ridges running down from the highest, its left side lit and its foot lost in the
    // ground.
    void mountain(Canvas& c, const Mark& k) const {
        const float kind = rollOf(k.h, 1), a = rollOf(k.h, 2), b = rollOf(k.h, 3), x = k.x, y = k.y;
        const bool crag = kind < 0.28f;
        const float W = (crag ? 11 + 4 * a : 18 + 9 * a) * k.size, H = (crag ? 13 + 6 * b : 24 + 14 * b) * k.size;
        const float peak = x + (rollOf(k.h, 4) - 0.5f) * W * 0.5f;
        const bool second = kind > 0.45f, third = kind > 0.80f;
        const float way = rollOf(k.h, 5) < 0.5f ? -1.0f : 1.0f;
        // The outline: how high the rock stands over its foot at each place across.
        const auto stands = [&](float px) {
            const auto cone = [&](float mid, float high, float wide) {
                return high * (1 - std::pow(std::abs(px - mid) / wide, 0.88f));
            };
            float h = cone(peak, H, px < peak ? peak - x + W : x + W - peak);
            if (second) h = std::max(h, cone(peak + way * W * 0.52f, H * (0.58f + 0.14f * a), W * 0.55f));
            if (third) h = std::max(h, cone(peak - way * W * 0.55f, H * (0.42f + 0.14f * b), W * 0.48f));
            return h + (noise(k.h, px / 3.4f, 1) - 0.5f) * 4.5f * std::min(1.0f, h / 8);
        };
        oval(c, x + W * 0.45f, y - 0.5f, W * 1.1f, W * 0.26f, 0x24241a, 0.42f, true);
        // The main ridge wanders down from the peak, toward the viewer.
        const float slant = (rollOf(k.h, 6) - 0.35f) * W * 0.55f;
        const auto ridgeAt = [&](float py) {
            const float down = std::clamp((py - (y - H)) / H, 0.0f, 1.0f);
            return peak + slant * down + (noise(k.h + 2, py / 5, 2) - 0.5f) * 7 * std::min(1.0f, down * 3);
        };
        const float turns = 2.4f + 1.4f * rollOf(k.h, 7);
        const auto side = [&](bool left, std::uint32_t rock) {
            shaded(c, x - W * 1.15f, y - H * 1.12f - 3, x + W * 1.15f, y + 4, rock, [&](float px, float py) {
                const float high = stands(px), up = y - py; // both over the foot
                const float inside = (high - up) * 0.62f;
                const float foot = ramp(-3.5f, 4.0f, up + (noise(k.h + 5, px / 4, 3) - 0.5f) * 5);
                float cover = std::clamp(inside + 0.5f, 0.0f, 1.0f) * foot;
                const float across = px - ridgeAt(py);
                if (left) cover *= std::clamp(0.5f - across, 0.0f, 1.0f); // drawn over the other side
                if (cover <= 0) return std::pair{0.0f, 0.0f};
                // Lesser ridges fan out from the top; each has a lit and a dark flank.
                const float down = std::clamp((py - (y - H)) / H, 0.05f, 1.0f);
                const float fan = std::abs(across) / (W * (0.25f + 0.85f * down)) * turns +
                                  (noise(k.h + 7, px / 7, py / 7) - 0.5f) * 0.9f;
                const float flank = fan - std::floor(fan);
                const float line = ramp(0.16f, 0.03f, flank) * ramp(0.10f, 0.3f, down) * (fan > 0.9f ? 0.34f : 0);
                const float grain = (noise(k.h + 9, px / 1.7f, py / 2.6f) - 0.5f) * 0.12f;
                float light = left ? 1.16f - 0.26f * flank : 0.80f + 0.20f * flank;
                light += grain - line - 0.10f * down;
                light -= 0.38f * std::clamp(1.1f - std::abs(across), 0.0f, 1.0f); // the ridge's own line
                return std::pair{cover, kEdgeLight + (light - kEdgeLight) * ramp(0.4f, 1.6f, inside)};
            });
        };
        const float warm = rollOf(k.h, 8);
        side(false, packed(mix(rgb(0x8f7c5c), rgb(0x857d6c), warm)));
        side(true, packed(mix(rgb(0xa8a294), rgb(0xb0a68c), warm)));
    }

    // A hill: a low round back or two, grass on it, with a few strokes down its shaded side.
    void hill(Canvas& c, const Mark& k) const {
        const float a = rollOf(k.h, 2), b = rollOf(k.h, 3), x = k.x, y = k.y;
        const float W = (13 + 8 * a) * k.size, H = W * (0.42f + 0.16f * b);
        const std::uint32_t grass = leafOf(k, 0x84954a, 0xa3a95c, 0xa8985a);
        const auto back = [&](float mid, float w, float h, std::uint32_t salt) {
            oval(c, mid + w * 0.45f, y - 0.3f, w * 1.0f, w * 0.22f, 0x2c3318, 0.36f, true);
            const float skew = (rollOf(k.h, static_cast<int>(salt)) - 0.5f) * 0.5f;
            shaded(c, mid - w, y - h - 2, mid + w, y + 4, grass, [&](float px, float py) {
                const float s = (px - mid) / w, e = std::abs(s + skew * (1 - s * s)); // its top off the middle
                if (e >= 1) return std::pair{0.0f, 0.0f};
                const float high = h * (1 - std::pow(e, 2.3f)) + (noise(k.h + salt, px / 5, 1) - 0.5f) * 1.3f;
                const float up = y - py, inside = (high - up) * (1 - 0.45f * e);
                const float cover =
                    std::clamp(inside + 0.5f, 0.0f, 1.0f) * ramp(-3, 3.5f, up + (noise(k.h + 5, px / 4, 3) - 0.5f) * 3);
                if (cover <= 0) return std::pair{0.0f, 0.0f};
                const float shade = ramp(-0.35f, 0.9f, s + 0.35f * (1 - up / h));
                const float light = 1.14f - 0.38f * shade + (noise(k.h + 9, px / 2.2f, py / 2.2f) - 0.5f) * 0.10f;
                return std::pair{cover, kEdgeLight + (light - kEdgeLight) * ramp(0.3f, 1.5f, inside)};
            });
            for (int i = 0; i < 4; ++i) { // strokes following the slope
                const float s = 0.18f + 0.17f * static_cast<float>(i) + 0.06f * rollOf(k.h, 40 + i);
                const float top = y - h * (1 - std::pow(s, 2.3f)) + 2.4f;
                const float len = h * (0.22f + 0.2f * rollOf(k.h, 50 + i));
                line(c, mid + w * s, top, mid + w * s + 1.8f + len * 0.35f, std::min(y, top + len), 1, 0x4a5426, 0.5f);
            }
        };
        const float way = b < 0.5f ? -1.0f : 1.0f;
        if (rollOf(k.h, 1) < 0.45f) back(x + way * W * 0.62f, W * 0.7f, H * 0.78f, 61); // one behind
        back(x, W, H, 62);
    }

    // Groves of one and of the other, with some of each among them.
    bool isConifer(const Mark& k, float stray) const {
        if (k.ground != Ground::MixedWoods) return k.ground == Ground::PineForest;
        return fbm(m_.seed + 39, k.x / 40, k.y / 40) + stray > 0.5f;
    }

    // Blades of grass or reeds from one foot, spreading to the top. `spread`: how far the outer ones lean.
    void blades(Canvas& c, float x, float y, int count, float wide, float high, float spread, std::uint32_t color,
                float a, std::uint32_t h) const {
        const float way = rollOf(h, 59) < 0.5f ? -1.0f : 1.0f;
        for (int i = 0; i < count; ++i) {
            const float t = (count > 1 ? 2 * static_cast<float>(i) / static_cast<float>(count - 1) - 1 : 0.0f) * way;
            const float x0 = x + t * wide + (rollOf(h, 60 + i) - 0.5f) * 1.2f, y0 = y + (rollOf(h, 80 + i) - 0.5f);
            const float top = high * (1 - 0.35f * std::abs(t)) * (0.7f + 0.5f * rollOf(h, 100 + i));
            const float lean = (t + (rollOf(h, 120 + i) - 0.5f) * 0.7f * way) * spread;
            line(c, x0, y0, x0 + lean * 0.35f, y0 - top * 0.6f, 1.2f, color, a);
            line(c, x0 + lean * 0.35f, y0 - top * 0.6f, x0 + lean, y0 - top, 0.9f, color, a);
        }
    }

    // Mostly tufts, close together in some places and none in others; seldom a bush or a stone.
    void grassMark(Canvas& c, const Mark& k) const {
        if (k.size < 0.76f) return; // no grass on a neighbour's sand or snow
        const float kind = rollOf(k.h, 1), a = rollOf(k.h, 2), b = rollOf(k.h, 3), s = k.size;
        const float x = k.x + (rollOf(k.h, 4) - 0.5f) * 9, y = k.y + (rollOf(k.h, 5) - 0.5f) * 12;
        if (kind < 0.012f) {
            const std::uint32_t leaf = leafOf(k, 0x5c7a35, 0x7c9140, 0x9a913f);
            bush(c, x, y, (4.2f + 1.8f * a) * s, leaf, k.h);
            if (b > 0.5f) bush(c, x + 6.5f * s, y + 1.5f, (3.0f + 1.4f * b) * s, shade(leaf, 1.05), k.h + 5);
            return;
        }
        if (kind < 0.024f) {
            const float r = (3.2f + 1.8f * a) * s;
            footShadow(c, x, y, r);
            foliage(c, x, y - r * 0.5f, r, r * 0.68f, 0xa5a288, k.h, 0.25f);
            return;
        }
        if (fbm(m_.seed + 37, x / 45, y / 45) + 0.18f * (kind - 0.5f) < 0.52f) return;
        const int count = 3 + static_cast<int>(b * 3.9f);
        blades(c, x, y, count, static_cast<float>(count) * 0.55f, (3.2f + 2.6f * a) * s, 2.0f, 0x4f6c30, 0.55f, k.h);
        if (a > 0.6f) blades(c, x + 5 * s, y + 2, 3, 1.3f, 3 * s, 1.6f, 0x4f6c30, 0.5f, k.h + 7);
    }

    // Things of the dry lands: a shadow on light ground, a stone, a bare shrub, a clump of dry grass.
    void dryShadow(Canvas& c, float x, float y, float w) const {
        oval(c, x + w * 0.5f, y + 0.2f, w * 1.2f, std::max(1.6f, w * 0.3f), 0x3a2a18, 0.42f, true);
    }
    void dryStone(Canvas& c, float x, float y, float w, float h, std::uint32_t rock, std::uint32_t salt) const {
        dryShadow(c, x, y, w);
        const float corner = (unitOf(salt >> 3) - 0.4f) * 0.7f;
        shaded(c, x - w - 1, y - h - 2, x + w + 1, y + 2, rock, [&](float px, float py) {
            const float s = (px - x) / w, up = y - py;
            const float high =
                h * (1 - std::pow(std::min(1.0f, std::abs(s)), 2.6f)) + (noise(salt, px / 2.4f, 1) - 0.5f) * h * 0.4f;
            const float inside = std::min({high - up, (1 - std::abs(s)) * w, up + 0.8f + 0.8f * (1 - s * s)});
            const float light = (s < corner + 0.3f * (1 - up / h) ? 1.12f : 0.76f) + 0.14f * (up / h - 0.5f);
            return std::pair{std::clamp(inside + 0.5f, 0.0f, 1.0f),
                             kEdgeLight + (light - kEdgeLight) * ramp(0.2f, 1.3f, inside)};
        });
    }
    void dryShrub(Canvas& c, float x, float y, float r, std::uint32_t twig, std::uint32_t h) const {
        dryShadow(c, x, y, r * 0.7f);
        const int n = 5 + static_cast<int>(h >> 9 & 3);
        for (int i = 0; i < n; ++i) {
            const float turn = -1.15f + 2.3f * (static_cast<float>(i) + rollOf(h, 60 + i)) / static_cast<float>(n);
            const float len = r * (0.65f + 0.5f * rollOf(h, 70 + i));
            const float ex = x + std::sin(turn) * len, ey = y - std::cos(turn) * len * 0.85f;
            line(c, x + std::sin(turn) * 0.8f, y, ex, ey, 1.1f, twig, 0.85f);
            const float mx = x + (ex - x) * 0.55f, my = y + (ey - y) * 0.55f, way = i & 1 ? 1.0f : -1.0f;
            line(c, mx, my, mx + way * r * 0.22f, my - r * 0.32f, 0.8f, twig, 0.7f);
        }
    }
    // Blades fan out from the foot, the middle ones taller; dark ones behind, light ones on the left in front.
    void dryGrass(Canvas& c, float x, float y, float r, std::uint32_t h) const {
        oval(c, x + r * 0.2f, y, r * 0.95f, std::max(1.3f, r * 0.24f), 0x4a3c1a, 0.28f, true);
        const int n = 5 + static_cast<int>(h >> 11 & 3);
        const float lean = (rollOf(h, 59) - 0.5f) * r * 0.5f;
        for (int pass = 0; pass < 2; ++pass)
            for (int i = 0; i < n; ++i) {
                const float s = 2 * (static_cast<float>(i) + rollOf(h, 60 + i)) / static_cast<float>(n) - 1;
                const float len = r * (1.5f - 0.7f * std::abs(s)) * (0.75f + 0.4f * rollOf(h, 70 + i));
                const float foot = x + s * r * 0.45f, tip = x + s * r * 0.95f + lean;
                if (pass == 0)
                    line(c, foot + 0.5f, y + 0.2f, tip + 0.5f, y - len, 1.0f, 0x6a5a2a, 0.7f);
                else
                    line(c, foot, y, tip, y - len + 0.4f, 0.6f, s < 0.2f ? 0xe0cd84 : 0xb7a154, 0.9f);
            }
    }
    // Baked earth heaped up by termites: a few steep lobes leaning on each other.
    void termiteMound(Canvas& c, float x, float y, float w, float h, std::uint32_t salt) const {
        dryShadow(c, x, y, w);
        const float peak = (unitOf(salt >> 4) - 0.5f) * 0.5f;
        shaded(c, x - w - 1, y - h - 2, x + w + 1, y + 2, 0x9c7a55, [&](float px, float py) {
            const float s = (px - x) / w, up = y - py;
            const auto lobe = [&](float mid, float high, float wide) {
                return high * (1 - std::pow(std::min(1.0f, std::abs(s - mid) / wide), 1.6f));
            };
            const float high =
                std::max({lobe(peak, h, 0.55f), lobe(-0.45f, h * 0.55f, 0.5f), lobe(0.5f, h * 0.4f, 0.48f)});
            const float inside = std::min((high - up) * 0.6f, up + 0.8f + 0.8f * (1 - s * s));
            const float light =
                1.14f - 0.42f * ramp(-0.25f, 0.45f, s - peak * 0.5f) + (noise(salt, px / 1.6f, py / 3) - 0.5f) * 0.2f;
            return std::pair{std::clamp(inside + 0.5f, 0.0f, 1.0f),
                             kEdgeLight + (light - kEdgeLight) * ramp(0.2f, 1.3f, inside)};
        });
    }

    // Trees stand in loose groups, with grass and little else between.
    void savannaMark(Canvas& c, const Mark& k) const {
        const float kind = rollOf(k.h, 1), a = rollOf(k.h, 2), b = rollOf(k.h, 3), x = k.x, y = k.y, s = k.size;
        const float trees = 0.10f + 0.42f * ramp(0.38f, 0.66f, fbm(m_.seed + 36, x / 70, y / 70));
        if (kind < trees) {
            Mark tree = k;
            tree.size = s * (0.78f + 0.42f * rollOf(k.h, 7));
            if (rollOf(k.h, 8) < 0.3f) { // a young one behind it
                const float way = b < 0.5f ? -1.0f : 1.0f;
                flatTree(c, {x + way * (9 + 5 * a), y - 3 - 3 * b, k.ground, hashOf(k.h, 1, 78), s * 0.62f});
            }
            flatTree(c, tree);
            if (a < 0.5f) dryGrass(c, x - 7 - 3 * b, y + 2, 3.4f * s, k.h);
            return;
        }
        const float rest = (kind - trees) / (1 - trees);
        if (rest < 0.09f) {
            const float w = (3.6f + 2.6f * a) * s;
            dryStone(c, x, y, w, w * (0.75f + 0.35f * b), 0xa89a7c, k.h);
            if (b > 0.4f) dryStone(c, x + w * 1.2f, y + 1.5f, w * 0.5f, w * 0.42f, 0xa29274, k.h + 1);
            dryGrass(c, x - w, y + 1.5f, 3.2f * s, k.h);
        } else if (rest < 0.14f && s > 0.93f) {
            termiteMound(c, x, y, (3.8f + 1.8f * a) * s, (5.5f + 5.0f * b) * s, k.h);
        } else if (rest < 0.26f) {
            bush(c, x, y, (3.2f + 1.8f * a) * s, leafOf(k, 0x7b8038, 0x9a9446, 0xb0913c), k.h);
        } else {
            const float r = (3.0f + 2.4f * a) * s;
            if (b > 0.35f) dryGrass(c, x + r * 1.7f, y - 1.6f, r * 0.75f, k.h + 1);
            dryGrass(c, x, y, r, k.h);
            if (b > 0.75f) dryGrass(c, x - r * 1.5f, y + 1.8f, r * 0.65f, k.h + 2);
        }
    }

    // ---- Farmland: blocks of land cut into fields of all sizes, bent so that nothing lines up.
    struct Vec {
        float x, y;
    };
    // A field by its place in its block. `h`: its own number.
    struct Plot {
        float x0, y0, x1, y1;
        std::uint32_t h;
    };
    struct Plots {
        std::array<Plot, 48> all;
        std::size_t count = 0;
        void add(const Plot& p) {
            if (count < all.size()) all[count++] = p;
        }
    };
    static constexpr float kBlockWide = 112, kBlockHigh = 88;
    static constexpr float kLongest = 1.8f, kNarrowest = 21; // a field's length by its width, and its least width

    // Cuts a block in two again and again, until no field is too long to be drawn from its middle.
    static Plots plotsOf(std::uint32_t h) {
        Plots todo, out;
        todo.add({0, 0, kBlockWide, kBlockHigh, h});
        while (todo.count > 0) {
            const Plot p = todo.all[--todo.count];
            const float w = p.x1 - p.x0, t = p.y1 - p.y0, lengthy = std::max(w, t), narrow = std::min(w, t);
            // Across its length, and never so that a piece is much longer than it's wide.
            const float least = std::max(narrow / kLongest, kNarrowest) / lengthy;
            const bool tooBig = w * w + t * t > 70 * 70;
            if (!tooBig && (least > 0.5f || rollOf(p.h, 1) > 0.6f)) {
                out.add(p);
                continue;
            }
            const bool upright = w > t; // the cut goes from top to bottom
            const float off = std::min(least, 0.5f), at = off + (1 - 2 * off) * rollOf(p.h, 3);
            Plot a = p, b = p;
            a.h = hashOf(p.h, 1, 5);
            b.h = hashOf(p.h, 2, 5);
            if (upright)
                a.x1 = b.x0 = p.x0 + w * at;
            else
                a.y1 = b.y0 = p.y0 + t * at;
            todo.add(a);
            todo.add(b);
        }
        return out;
    }

    // From the straight plan of the blocks to the map: turned, and bent gently, so no field is stretched.
    static constexpr float kNear = 66; // how far a spot and a field it draws can be apart on the plan
    static constexpr float kPlanCos = 0.940f, kPlanSin = 0.342f;
    Vec fromPlan(float u, float v) const {
        const float x = u * kPlanCos - v * kPlanSin, y = u * kPlanSin + v * kPlanCos;
        return {x + (noise(m_.seed + 14, u / 330, v / 330) - 0.5f) * 64,
                y + (noise(m_.seed + 15, u / 330, v / 330) - 0.5f) * 64};
    }

    struct Field {
        std::array<Vec, 4> at; // its corners, clockwise from the top left
        std::uint32_t h;
        Vec spot(float u, float v) const { // a place in it, 0..1 across and down
            const float tx = at[0].x + (at[1].x - at[0].x) * u, ty = at[0].y + (at[1].y - at[0].y) * u;
            const float bx = at[3].x + (at[2].x - at[3].x) * u, by = at[3].y + (at[2].y - at[3].y) * u;
            return {tx + (bx - tx) * v, ty + (by - ty) * v};
        }
        // How far a place is inside one of its sides, in pixels.
        float inside(std::size_t side, float x, float y) const {
            const Vec a = at[side], b = at[(side + 1) % 4];
            const float dx = b.x - a.x, dy = b.y - a.y;
            return (dx * (y - a.y) - dy * (x - a.x)) / std::sqrt(dx * dx + dy * dy);
        }
        float side(std::size_t i) const {
            const Vec a = at[i], b = at[(i + 1) % 4];
            return std::hypot(b.x - a.x, b.y - a.y);
        }
    };

    // Whether the whole field lies on open farmland: off the beach, and clear of what stands on other terrains.
    bool hasRoom(const Field& f) const {
        for (const auto [u, v] :
             {Vec{0.5f, 0.5f}, Vec{0.1f, 0.1f}, Vec{0.9f, 0.1f}, Vec{0.9f, 0.9f}, Vec{0.1f, 0.9f}}) {
            const Vec p = f.spot(u, v);
            if (coastAt(p.x, p.y) < 13) return false;
            Weights w, plain;
            weightsAt(p.x, p.y, w, plain);
            if (plain[static_cast<std::size_t>(Ground::Farmland)] + plain[0] < 0.78f) return false;
        }
        return true;
    }

    void drawField(Canvas& c, const Field& f) const {
        struct Crop {
            std::uint32_t color;
            float rows, gap; // how strong its furrows are, and how far apart
        };
        static constexpr std::array<Crop, 8> kCrops = {{{0xc8b264, 0.10f, 3.4f},   // wheat
                                                        {0xd2c07c, 0.08f, 3.4f},   // stubble
                                                        {0xc0ab5e, 0.11f, 3.8f},   // barley
                                                        {0x86994c, 0.15f, 4.0f},   // green
                                                        {0x748a45, 0.15f, 4.4f},   // roots
                                                        {0x9c7e56, 0.19f, 3.8f},   // ploughed
                                                        {0xa5aa62, 0.0f, 4.0f},    // fallow
                                                        {0x97a355, 0.05f, 4.0f}}}; // hay
        const Crop crop = kCrops[static_cast<std::size_t>(rollOf(f.h, 10) * 8) % kCrops.size()];
        const std::uint32_t color = packed(lit(rgb(crop.color), 0.95f + 0.1f * rollOf(f.h, 11)));
        // Furrows run along its length, turning from one side's slant to the other's.
        const bool across = f.side(0) + f.side(2) > f.side(1) + f.side(3);
        const std::size_t from = across ? 0 : 1, to = across ? 2 : 3;
        const float deep = across ? (f.side(1) + f.side(3)) / 2 : (f.side(0) + f.side(2)) / 2;
        const float count = std::max(2.0f, std::round(deep / crop.gap));
        float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
        for (const Vec& p : f.at) {
            x0 = std::min(x0, p.x);
            y0 = std::min(y0, p.y);
            x1 = std::max(x1, p.x);
            y1 = std::max(y1, p.y);
        }
        const auto depth = [&](float x, float y) { // pixels from its edge, with rounded corners
            const float a = std::min(f.inside(0, x, y), f.inside(2, x, y)),
                        b = std::min(f.inside(1, x, y), f.inside(3, x, y));
            const float r = 3.5f, d = a < r && b < r ? r - std::hypot(r - a, r - b) : std::min(a, b);
            return d + (noise(f.h, x / 6, y / 6) - 0.5f) * 1.7f;
        };
        shape(c, x0, y0, x1 + 4, y1 + 4, 0x2c3318,
              [&](float x, float y) { return 0.32f * ramp(-1.5f, 2.5f, depth(x - 1.6f, y - 2)); });
        shaded(c, x0 - 1, y0 - 1, x1 + 1, y1 + 1, color, [&](float x, float y) {
            const float in = depth(x, y), cover = std::clamp(in + 0.5f, 0.0f, 1.0f);
            if (cover <= 0) return std::pair{0.0f, 0.0f};
            const float a = f.inside(from, x, y), b = f.inside(to, x, y);
            const float row = a / std::max(0.1f, a + b) * count + (noise(f.h + 1, x / 9, y / 9) - 0.5f) * 0.35f;
            const float part = std::abs(row - std::floor(row) - 0.5f) * 2; // 1 in the furrow
            const float worn = 0.55f + 0.9f * noise(f.h + 2, x / 8, y / 8);
            const float patch = (noise(f.h + 3, x / 13, y / 13) - 0.5f) * 0.13f;
            const float grain = (noise(f.h + 4, x / 1.8f, y / 1.8f) - 0.5f) * 0.09f;
            const float light = 1.03f + patch + grain + crop.rows * (0.4f - 1.4f * ramp(0.35f, 0.95f, part)) * worn;
            return std::pair{cover, 0.46f + (light - 0.46f) * ramp(0.6f, 1.9f, in)};
        });
    }

    // A small stack of hay: a steep dome, its straw hanging down.
    void haystack(Canvas& c, float x, float y, std::uint32_t h) const {
        const float w = 3.8f + 1.0f * rollOf(h, 1), t = w * (1.45f + 0.4f * rollOf(h, 2));
        footShadow(c, x, y, w * 1.1f);
        shaded(c, x - w - 1, y - t - 1, x + w + 1, y + 1, 0xc2a252, [&](float px, float py) {
            const float up = (y - py) / t, s = (px - x) / w;
            if (up > 1 || up < -0.2f) return std::pair{0.0f, 0.0f};
            const float half = w * std::pow(1 - std::max(0.0f, up), 0.62f);
            const float in = std::min(half - std::abs(px - x), y + 0.6f * (1 - s * s) - py);
            const float straw = noise(h, px / 1.1f + s * up * 2, py / 3) - 0.5f;
            const float light = 1.16f - 0.34f * ramp(-0.5f, 0.9f, s) + straw * 0.3f;
            return std::pair{std::clamp(in + 0.7f, 0.0f, 1.0f), kEdgeLight + (light - kEdgeLight) * ramp(0, 1.1f, in)};
        });
    }

    // A small barn with its gable to the left and a thatched roof.
    void barn(Canvas& c, float x, float y, std::uint32_t h) const {
        const float w = 7.5f + 1.5f * rollOf(h, 1), wall = 5.2f, roof = 6.4f, gable = 3.4f;
        oval(c, x + w * 0.6f, y + 0.5f, w * 1.3f, 3.6f, 0x1c2410, 0.5f, true);
        const float left = x - w, eave = y - wall;
        // How far inside the gable, the long wall and the roof a place is.
        const auto front = [&](float px, float py) {
            const float s = std::abs(px - left - gable);
            return std::min({gable - s, y - 0.4f - py, (py - eave + roof * (1 - s / gable)) * 0.6f});
        };
        const auto along = [&](float px, float py) { return std::min({px - left - gable * 2, x + w - px, y - py}); };
        const auto cover = [&](float px, float py) {
            const float up = eave + 1.2f - py, slip = left + gable + gable * (1 - up / roof) * 1.15f;
            return std::min({up, py - eave + roof + 0.4f, px - slip + 0.6f, x + w + 1.2f - up * 0.12f - px});
        };
        const auto part = [&](std::uint32_t color, float light, bool thatch, const auto& in) {
            shaded(c, left - 2, eave - roof - 2, x + w + 3, y + 1, color, [&](float px, float py) {
                const float d = in(px, py), grain = noise(h, px / 1.2f, thatch ? py / 4 : 1.0f) - 0.5f;
                return std::pair{std::clamp(d + 1, 0.0f, 1.0f),
                                 kEdgeLight + (light + grain * 0.22f - kEdgeLight) * ramp(-0.3f, 0.9f, d)};
            });
        };
        part(0x9c8a6c, 0.78f, false, along);
        part(0xb8a585, 1.08f, false, front);
        shape(c, left + gable - 1.3f, y - 4, left + gable + 1.3f, y, 0x3a2c1c, [](float, float) { return 0.9f; });
        part(rollOf(h, 2) < 0.6f ? 0x9a7443 : 0x8a5a40, 1.02f, true, cover);
    }

    // The spots of drawMarks go missing one by one toward a border, in this order: the lowest last.
    static float lateness(std::uint32_t h) { return unitOf(h * 48271u >> 7); }
    // Whether it's this spot that draws the field with this middle: of the nine around it, the last to go missing. So
    // whether there is a field is left to `plot`.
    bool drawsFieldAt(const Mark& k, const Vec& mid) const {
        const int row = floorOf(mid.y / kFieldGap);
        std::uint32_t best = 0;
        float least = 2;
        for (int j = row - 1; j <= row + 1; ++j) {
            const int col = floorOf(mid.x / kFieldGap - (j & 1 ? 0.5f : 0.0f)); // every second row is moved over
            for (int i = col - 1; i <= col + 1; ++i) {
                const std::uint32_t h = hashOf(m_.seed + 200 + static_cast<std::uint32_t>(Ground::Farmland), i, j);
                if (lateness(h) < least) {
                    least = lateness(h);
                    best = h;
                }
            }
        }
        return best == k.h && std::abs(mid.x - k.x) < 3 * kFieldGap && std::abs(mid.y - k.y) < 3 * kFieldGap;
    }

    void farmlandMark(Canvas& c, const Mark& k) const {
        if (lateness(k.h) > 0.6f) return; // one of nine is nearly always lower
        const float u = k.x * kPlanCos + k.y * kPlanSin, v = k.y * kPlanCos - k.x * kPlanSin;
        for (int row = floorOf((v - kNear) / kBlockHigh); row <= floorOf((v + kNear) / kBlockHigh); ++row) {
            const float shift = rollOf(hashOf(m_.seed + 17, 0, row), 1) * kBlockWide;
            for (int col = floorOf((u - shift - kNear) / kBlockWide); col <= floorOf((u - shift + kNear) / kBlockWide);
                 ++col) {
                const float bx = static_cast<float>(col) * kBlockWide + shift,
                            by = static_cast<float>(row) * kBlockHigh;
                const Plots plots = plotsOf(hashOf(m_.seed + 16, col, row));
                for (std::size_t n = 0; n < plots.count; ++n) {
                    const Plot& p = plots.all[n];
                    const Vec mid = fromPlan(bx + (p.x0 + p.x1) / 2, by + (p.y0 + p.y1) / 2);
                    if (!drawsFieldAt(k, mid)) continue;
                    // A lane is left around it, wider at some corners, so few fields are quite square.
                    const auto lane = [&](int which) {
                        return 1.0f + 6.5f * rollOf(p.h, which) * rollOf(p.h, which + 9);
                    };
                    const float x0 = bx + p.x0, y0 = by + p.y0, x1 = bx + p.x1, y1 = by + p.y1;
                    Field f{{fromPlan(x0 + lane(20), y0 + lane(21)), fromPlan(x1 - lane(22), y0 + lane(23)),
                             fromPlan(x1 - lane(24), y1 - lane(25)), fromPlan(x0 + lane(26), y1 - lane(27))},
                            p.h};
                    // Bent too long to be drawn whole, it's made smaller.
                    float far = 1;
                    for (const Vec& q : f.at) far = std::max(far, std::hypot(q.x - mid.x, q.y - mid.y));
                    const float room = static_cast<float>(kMarkReach) - 5 - std::hypot(mid.x - k.x, mid.y - k.y);
                    const float keep = std::min(1.0f, room / far);
                    for (Vec& q : f.at) q = {mid.x + (q.x - mid.x) * keep, mid.y + (q.y - mid.y) * keep};
                    plot(c, f);
                }
            }
        }
    }

    // One plot of land: a field, or left as meadow, and what stands on it. Meadow only away from the borders, where
    // fields get fewer anyway.
    void plot(Canvas& c, const Field& f) const {
        const float narrow = std::min(f.side(0) + f.side(2), f.side(1) + f.side(3)) / 2;
        if (narrow < 8 || !hasRoom(f)) return;
        const Vec middle = f.spot(0.5f, 0.5f);
        Weights w, plain;
        weightsAt(middle.x, middle.y, w, plain);
        const float amount = plain[static_cast<std::size_t>(Ground::Farmland)];
        if (amount < 0.22f + 0.34f * rollOf(f.h, 29)) return;
        const bool inner = amount > 0.75f;
        const float thing = rollOf(f.h, 31);
        if (inner && rollOf(f.h, 30) < 0.2f) {
            const Vec p = f.spot(0.35f + 0.3f * rollOf(f.h, 33), 0.55f + 0.15f * rollOf(f.h, 34));
            if (thing < 0.55f)
                leafyTree(c, {p.x, p.y, Ground::Farmland, hashOf(f.h, 3, 3), 1});
            else if (thing < 0.8f)
                barn(c, p.x, p.y, f.h);
            return;
        }
        drawField(c, f);
        // A piece of hedgerow along a side: bushes of all sizes, close together. The far sides first.
        const std::uint32_t leaf = packed(mix(rgb(0x55702f), rgb(0x6f8036), rollOf(f.h, 32)));
        for (const std::size_t side : {std::size_t{0}, std::size_t{3}, std::size_t{1}, std::size_t{2}}) {
            const int s = static_cast<int>(side);
            if (rollOf(f.h, 40 + s) > 0.2f) continue;
            const Vec a = f.at[side], b = f.at[(side + 1) % 4];
            const float len = f.side(side), from = len * 0.5f * rollOf(f.h, 44 + s);
            const float to = std::min(len - 3, from + len * (0.3f + 0.5f * rollOf(f.h, 48 + s)));
            int n = 0;
            for (float at = from + 3; at < to; ++n) {
                const float big = rollOf(f.h, 100 + s * 40 + n), r = 2.2f + 2.6f * big * big;
                const float off = (rollOf(f.h, 300 + s * 40 + n) - 0.5f) * 1.8f;
                bush(c, a.x + (b.x - a.x) * at / len + off, a.y + (b.y - a.y) * at / len + 1 + off * 0.5f, r, leaf,
                     hashOf(f.h, s, n));
                at += r * (1.1f + 0.8f * rollOf(f.h, 500 + s * 40 + n));
            }
        }
        // Hay on the reaped ones.
        if (rollOf(f.h, 10) * 8 < 3 && thing > 0.55f && narrow > 17) {
            const int n = 1 + static_cast<int>(rollOf(f.h, 35) * 3);
            for (int i = 0; i < n; ++i) {
                const float along = (static_cast<float>(i) + 0.3f + 0.4f * rollOf(f.h, 60 + i)) / static_cast<float>(n);
                const Vec p = f.spot(0.2f + 0.6f * along, 0.4f + 0.38f * rollOf(f.h, 70 + i));
                haystack(c, p.x, p.y, hashOf(f.h, 4, i));
            }
        }
    }

    // Reeds, some with brown heads: a dark clump behind and lighter stems before it.
    void reeds(Canvas& c, float x, float y, float s, std::uint32_t h) const {
        const float a = rollOf(h, 2), b = rollOf(h, 3);
        const int count = 4 + static_cast<int>(a * 6.9f);
        const float wide = (1.6f + static_cast<float>(count) * 0.55f) * s, high = (7 + 5 * b) * s;
        oval(c, x + 1, y + 0.4f, wide + 3, 2.2f, 0x1c2410, 0.45f, true);
        blades(c, x + 0.7f, y + 0.3f, count + 2, wide + 0.6f, high, 2.6f, 0x2b331a, 0.85f, h);
        blades(c, x, y, count, wide, high * 0.92f, 2.2f, 0x8b9350, 0.9f, h + 1);
        if (rollOf(h, 6) < 0.55f) return;
        for (int i = 0; i < 1 + count / 4; ++i) { // cattails
            const float t = (rollOf(h, 20 + i) - 0.5f) * 2, x0 = x + t * wide, x1 = x0 + t * 1.6f;
            const float top = y - high * (0.9f + 0.4f * rollOf(h, 30 + i));
            line(c, x0, y, x1, top, 1, 0x3a4222, 0.9f);
            line(c, x1, top, x1, top + 2.2f * s, 2.3f, 0x2f2316, 0.9f);
            line(c, x1 - 0.2f, top + 0.2f, x1 - 0.2f, top + 2.0f * s, 1.1f, 0x77603c, 0.9f);
        }
    }

    // A crooked stem with bare boughs, wider at its foot. Returns where it ends.
    std::pair<float, float> gnarled(Canvas& c, float x, float y, float high, float wide, bool bare,
                                    std::uint32_t h) const {
        const float way = rollOf(h, 7) < 0.5f ? -1.0f : 1.0f, bend = way * high * (0.10f + 0.12f * rollOf(h, 8));
        const float mx = x + bend, my = y - high * 0.45f, tx = x + bend * 0.3f, ty = y - high * (bare ? 0.70f : 0.85f);
        for (int pass = 0; pass < 2; ++pass) { // the dark edge, then the wood
            const float more = pass == 0 ? 1.5f : 0.0f;
            const std::uint32_t wood = pass == 0 ? 0x2c2114 : 0x76755b;
            const float o = pass == 0 ? 0.0f : -0.3f;
            line(c, x + o, y - 1, x - wide * 0.9f + o, y + 0.6f, wide * 0.5f + more, wood, 1);
            line(c, x + o, y - 1, x + wide * 0.9f + o, y + 0.9f, wide * 0.5f + more, wood, 1);
            line(c, x + o, y, mx + o, my, wide + more, wood, 1);
            line(c, mx + o, my, tx + o, ty, wide * 0.8f + more, wood, 1);
            if (!bare) continue;
            for (int i = 0; i < 4; ++i) {
                const float side = (i & 1 ? way : -way), from = 0.15f + 0.28f * static_cast<float>(i);
                const float x0 = mx + (tx - mx) * std::min(1.0f, from), y0 = my + (ty - my) * std::min(1.0f, from);
                const float len = high * (0.22f + 0.22f * rollOf(h, 40 + i));
                const float x1 = x0 + side * len * 0.62f, y1 = y0 - len * (0.35f + 0.5f * rollOf(h, 44 + i));
                const float x2 = x1 + side * len * (0.8f * rollOf(h, 48 + i)),
                            y2 = y1 - len * (0.5f + 0.5f * rollOf(h, 52 + i));
                line(c, x0 + o, y0, x1 + o, y1, wide * 0.38f + more, wood, 1);
                line(c, x1 + o, y1, x2 + o, y2, 0.7f + more * 0.8f, wood, 1);
                line(c, x1 + o, y1, x1 + side * len * 0.45f + o, y1 + len * 0.12f, 0.6f + more * 0.7f, wood, 1);
            }
        }
        return {tx, ty};
    }

    // A swamp's tree: bare, or with leaves hanging down in strands.
    void swampTree(Canvas& c, float x, float y, const Mark& k) const {
        const float a = rollOf(k.h, 2), b = rollOf(k.h, 3), s = k.size;
        const bool bare = rollOf(k.h, 10) < 0.45f;
        const float high = (bare ? 18 + 8 * a : 16 + 6 * a) * s, r = (6.6f + 2.6f * b) * s;
        footShadow(c, x, y, bare ? 5 * s : r);
        const auto [tx, ty] = gnarled(c, x, y, high, (bare ? 2.4f + 0.8f * b : 2.0f + 0.5f * b) * s, bare, k.h);
        if (bare) return;
        const std::uint32_t leaf = leafOf(k, 0x52663a, 0x71803f, 0x8f8a52);
        const float way = rollOf(k.h, 13) < 0.5f ? -1.0f : 1.0f;
        // A bough of leaves, wider than high, with moss hanging from its underside.
        const auto bough = [&](float cx, float cy, float rx, float light, int salt) {
            const int strands = 4 + static_cast<int>(rx * 0.55f);
            for (int pass = 0; pass < 2; ++pass)
                for (int i = 0; i < strands; ++i) {
                    const float t =
                        2 * (static_cast<float>(i) + rollOf(k.h, salt + i)) / static_cast<float>(strands) - 1;
                    const float px = cx + t * rx * 0.88f, len = (2.5f + 5.5f * rollOf(k.h, salt + 20 + i)) * s;
                    const std::uint32_t moss = pass == 0 ? shade(leaf, 0.36) : shade(leaf, light - 0.12 - 0.14 * t);
                    line(c, px, cy, px, cy + rx * 0.2f + len, pass == 0 ? 2.9f : 1.5f, moss, 1);
                }
            foliage(c, cx, cy, rx, rx * 0.56f, shade(leaf, light), k.h + static_cast<std::uint32_t>(salt), 0.35f);
        };
        bough(tx + way * r * 0.62f, ty + r * 0.28f, r * 0.66f, 0.92f, 140);
        bough(tx - way * r * 0.55f, ty + r * 0.10f, r * 0.72f, 0.97f, 200);
        foliage(c, tx + way * r * 0.08f, ty - r * 0.34f, r * 0.80f, r * 0.52f, shade(leaf, 1.06), k.h + 3, 0.35f);
    }

    // A swamp too small for the ground to have water gets one pond, drawn whole, where there is most of the swamp.
    std::optional<Mark> pondNear(float x, float y) const {
        const auto most = [&](float mx, float my) {
            // The spots around, placed as `drawMarks` does.
            constexpr auto kSwamp = static_cast<std::uint32_t>(Ground::Swamp);
            const auto [gap, chance] = spacing(Ground::Swamp, false);
            const float some = static_cast<float>(std::clamp(m_.blend, 0.0, 1.0)) * 0.42f;
            const int ci = floorOf(mx / gap), cj = floorOf(my / gap);
            Mark best{0, 0, Ground::Swamp, 0, 0};
            for (int j = cj - 3; j <= cj + 3; ++j)
                for (int i = ci - 3; i <= ci + 3; ++i) {
                    const std::uint32_t h = hashOf(m_.seed + 200 + kSwamp, i, j);
                    if (unitOf(h * 2654435761u >> 8) >= chance) continue;
                    const float px = (static_cast<float>(i) + 0.2f + 0.6f * unitOf(h) + (j & 1 ? 0.5f : 0.0f)) * gap;
                    const float py = (static_cast<float>(j) + 0.2f + 0.6f * unitOf(h >> 16)) * gap;
                    if (px < 0 || py < 0 || px >= static_cast<float>(m_.width) || py >= static_cast<float>(m_.height))
                        continue;
                    if (coastAt(px, py) < 32) continue;
                    const float amount = swampAt(px, py);
                    if (amount < std::max(0.2f, 0.5f + (unitOf(h * 48271u >> 7) - 0.5f) * 2 * some)) continue;
                    if (amount > best.size) best = {px, py, Ground::Swamp, h, amount};
                }
            return best;
        };
        if (swampAt(x, y) > 0.93f) return std::nullopt;
        const Mark best = most(x, y);
        if (best.size <= 0 || best.size > 0.93f || most(best.x, best.y).h != best.h) return std::nullopt;
        for (int j = -4; j <= 2; ++j)
            for (int i = -4; i <= 4; ++i)
                if (waterAt(best.x + static_cast<float>(i) * 7, best.y + static_cast<float>(j) * 7) > 0.4f)
                    return std::nullopt;
        return best;
    }

    // The pond lies behind its spot, so that what stands before it is drawn over it.
    void smallPond(Canvas& c, const Mark& k) const {
        const float a = rollOf(k.h, 2), b = rollOf(k.h, 3), grown = 0.8f + 0.3f * ramp(0.25f, 0.8f, k.size);
        const float rx = (14 + 4 * a) * grown, ry = rx * (0.52f + 0.12f * b), x = k.x, y = k.y - ry - 1;
        const auto in = [&](float px, float py) { // pixels from the edge, over 0 in the water
            const float dx = (px - x) / rx, dy = (py - y) / ry, d = std::sqrt(dx * dx + dy * dy) + 0.001f;
            return (0.82f + 0.36f * noise(k.h, 9 + dx / d * 1.3f, 9 + dy / d * 1.3f) - d) * ry;
        };
        const auto layer = [&](std::uint32_t color, const std::function<float(float)>& cover) {
            shape(c, x - rx * 1.3f - 2, y - ry * 1.3f - 2, x + rx * 1.3f + 2, y + ry * 1.3f + 2, color,
                  [&](float px, float py) { return cover(in(px, py)); });
        };
        oval(c, x, y, rx + 19, ry + 15, 0x55643a, 0.95f, true); // wet ground around it
        const float side = b < 0.5f ? -1.0f : 1.0f;
        if (rollOf(k.h, 14) < 0.9f) swampTree(c, x + side * (rx + 4), y - ry * 0.35f, {k.x, k.y, k.ground, k.h, 0.9f});
        layer(0x333a22, [](float d) { return 0.85f * ramp(-1.6f, -0.4f, d); });
        layer(0x3a5146, [](float d) { return ramp(0.0f, 1.2f, d); });
        shape(c, x - rx * 1.3f, y - ry * 1.3f, x + rx * 1.3f, y + ry * 1.3f, 0x5e7d70, [&](float px, float py) {
            return 0.75f * ramp(0.8f, 4, in(px, py)) * ramp(-0.9f, 0.6f, (px - x) / rx * 0.4f + (py - y) / ry);
        });
        reeds(c, x - side * rx * 0.85f, y + ry * 0.35f, 0.85f, k.h + 21);
        reeds(c, x + side * rx * 0.55f, y + ry * 0.95f, 0.65f, k.h + 22);
        if (a > 0.4f) reeds(c, x - side * rx * 0.25f, y - ry * 0.9f, 0.6f, k.h + 23);
    }

    void swampMark(Canvas& c, const Mark& k) const {
        const float kind = rollOf(k.h, 1), a = rollOf(k.h, 2), b = rollOf(k.h, 3), s = k.size;
        float x = k.x + (rollOf(k.h, 4) - 0.5f) * 6, y = k.y + (rollOf(k.h, 5) - 0.5f) * 6;
        const auto water = [&](float px, float py) { return waterAt(px, py); };
        if (const auto pond = pondNear(k.x, k.y)) {
            if (pond->h == k.h) {
                smallPond(c, *pond);
                return;
            }
            if (std::abs(k.x - pond->x) < 27 && k.y > pond->y - 30 && k.y < pond->y + 7) return; // room for it
        }
        const float in = water(x, y);
        const float patch = fbm(m_.seed + 40, x / 38, y / 38);
        if (in > -7) {
            // Reeds stand at the water's edge, in some stretches of it.
            if (patch + 0.25f * (kind - 0.5f) < 0.52f) {
                if (in > 3 && kind > 0.78f) // leaves on the water
                    for (int i = 0; i < 3; ++i) {
                        const float px = x + (rollOf(k.h, 20 + i) - 0.5f) * 9,
                                    py = y + (rollOf(k.h, 24 + i) - 0.5f) * 5;
                        if (water(px, py) < 2.2f) continue;
                        oval(c, px, py + 0.5f, 1.9f, 1.3f, 0x26352a, 0.7f);
                        oval(c, px, py, 1.6f, 1.0f, 0x7f9a55, 0.95f);
                    }
                return;
            }
            const float gx = (water(x + 2, y) - water(x - 2, y)) / 4, gy = (water(x, y + 2) - water(x, y - 2)) / 4;
            const float steep = std::max(0.08f, gx * gx + gy * gy), go = -0.8f - in;
            x += std::clamp(go * gx / steep, -9.0f, 9.0f);
            y += std::clamp(go * gy / steep, -9.0f, 9.0f);
            const float there = water(x, y);
            if (std::abs(there + 0.8f) < 3 && poolStands(x, y, there) > 0.5f)
                reeds(c, x, y, s * (0.75f + 0.45f * b), k.h);
            return;
        }
        if (kind < 0.09f + 0.16f * ramp(0.5f, 0.65f, patch)) {
            if (s > 0.78f) swampTree(c, x, y, k);
        } else if (kind > 0.985f && s > 0.9f) { // a fallen log
            const float len = (5 + 3 * a) * s, rise = (b - 0.5f) * 4;
            oval(c, x + 1.5f, y + 1.8f, len + 2, 2.6f, 0x1c2410, 0.45f, true);
            line(c, x - len, y + rise, x + len, y - rise, 5.0f, 0x2c2114, 1);
            line(c, x - len, y + rise - 0.2f, x + len, y - rise - 0.2f, 3.4f, 0x625c43, 1);
            line(c, x - len + 1, y + rise - 1, x + len - 2, y - rise - 1, 1.1f, 0x8f8a62, 0.8f);
            oval(c, x + len, y - rise - 0.2f, 1.3f, 1.8f, 0xb39c72, 1);
        } else if (kind > 0.72f) { // a tussock
            const float w = (2.4f + 1.8f * a) * s;
            const int count = 5 + static_cast<int>(a * 3);
            oval(c, x + 1, y + 0.4f, w + 2.4f, 1.9f, 0x1c2410, 0.4f, true);
            blades(c, x + 0.6f, y + 0.3f, count, w * 0.6f, (4.6f + 2 * b) * s, w, 0x333d1f, 0.7f, k.h);
            blades(c, x, y, count, w * 0.5f, (4.2f + 2 * b) * s, w * 0.9f, 0x8f9a55, 0.75f, k.h + 1);
        }
    }

    // A dune: a long back up from the left, a sharp crest winding down toward the viewer, and shade behind it.
    void dune(Canvas& c, float x, float y, float W, float H, std::uint32_t h) const {
        const float top = -0.05f + 0.38f * rollOf(h, 21), peak = x + top * W;
        const float bend = 0.10f + 0.16f * rollOf(h, 22), drift = -0.42f + 0.40f * rollOf(h, 23);
        const float round = 1.35f + 0.9f * rollOf(h, 24);
        const std::uint32_t sand = packed(mix(rgb(0xd9bd80), rgb(0xe2ca92), rollOf(h, 25)));
        oval(c, x + W * 0.42f, y - 0.4f, W * 1.0f, W * 0.17f, 0x6b4e28, 0.34f, true);
        const auto stands = [&](float px) {
            const float s = (px - x) / W;
            if (s <= -1 || s >= 1) return -9.0f;
            const float e = s < top ? (top - s) / (1 + top) : (s - top) / (1 - top);
            const float high = s < top ? 1 - std::pow(e, round) : std::pow(1 - e, 1.25f);
            return H * high + (noise(h, px / 7, 1) - 0.5f) * 1.1f;
        };
        shaded(c, x - W, y - H - 2, x + W, y + 4, sand, [&](float px, float py) {
            const float s = (px - x) / W, up = y - py, high = stands(px), inside = (high - up) * 0.9f;
            const float cover = std::clamp(inside + 0.5f, 0.0f, 1.0f) *
                                ramp(-3, 3, up + (noise(h + 5, px / 5, 3) - 0.5f) * 2.5f + 2 * (1 - s * s) - 1);
            if (cover <= 0) return std::pair{0.0f, 0.0f};
            const float down = std::clamp(1 - up / H, 0.0f, 1.0f);
            const float across = px - peak - W * (bend * std::sin(down * 5.2f) * (0.4f + 0.6f * down) + drift * down);
            const float shadow = std::clamp(across + 0.5f, 0.0f, 1.0f);
            const float behind = 0.66f + 0.20f * ramp(0, W * 0.8f, across) + 0.10f * down;
            const float light = 1.10f - 0.08f * down + (behind - 1.10f + 0.08f * down) * shadow -
                                0.30f * std::clamp(1.1f - std::abs(across), 0.0f, 1.0f) * ramp(1.0f, 0.45f, down);
            const float rim = 0.54f; // a softer edge than on rock
            return std::pair{cover, rim + (light - rim) * ramp(0.2f, 1.4f, inside)};
        });
        // Wind strokes along its lit back.
        const int n = W > 15 ? 3 : 1;
        for (int i = 0; i < n; ++i) {
            const float deep = H * (0.24f + 0.2f * static_cast<float>(i));
            float at = x + W * (-0.62f + 0.16f * static_cast<float>(i) + 0.14f * rollOf(h, 30 + i));
            const float step = W * (0.07f + 0.04f * rollOf(h, 34 + i));
            for (int part = 0; part < 4; ++part, at += step) {
                const float y0 = y - stands(at) + deep, y1 = y - stands(at + step) + deep;
                if (y0 < y && y1 < y) line(c, at, y0, at + step, y1, 0.9f, 0x9a7a45, 0.42f);
            }
        }
    }

    void cactus(Canvas& c, float x, float y, float h, std::uint32_t salt) const {
        const float left = h * (0.32f + 0.2f * rollOf(salt, 41)), right = h * (0.40f + 0.2f * rollOf(salt, 42));
        const float arm = 2.7f + 0.8f * rollOf(salt, 43), kind = rollOf(salt, 44);
        dryShadow(c, x, y, h * 0.3f);
        for (int pass = 0; pass < 3; ++pass) { // the dark edge, the green, its lit side
            const std::uint32_t color = pass == 0 ? 0x28301a : pass == 1 ? 0x6f7a47 : 0x9aa268;
            const float w = pass == 0 ? 3.7f : pass == 1 ? 2.2f : 0.8f, off = pass == 2 ? -0.6f : 0.0f;
            const auto limb = [&](float x0, float y0, float x1, float y1, float thin) {
                line(c, x + x0 + off, y - y0, x + x1 + off, y - y1, w - (pass < 2 ? thin : 0), color, 1);
            };
            if (kind < 0.75f) {
                if (pass < 2) limb(0, left, -arm, left, 0.5f);
                limb(-arm, left, -arm, left + h * 0.27f, 0.5f);
            }
            if (kind > 0.3f) {
                if (pass < 2) limb(0, right, arm, right, 0.5f);
                limb(arm, right, arm, right + h * 0.24f, 0.5f);
            }
            limb(0, 0.6f, 0, h, 0);
        }
    }

    // Toward a border the dunes are smaller and give way to stones and shrubs.
    void desertMark(Canvas& c, const Mark& k) const {
        const float kind = rollOf(k.h, 1), a = rollOf(k.h, 2), b = rollOf(k.h, 3), x = k.x, y = k.y, s = k.size;
        const float deep = ramp(0.84f, 0.99f, s);
        if (kind < 0.64f * deep) {
            const float W = (12.5f + 18 * a * a) * (0.5f + 0.5f * deep), H = W * (0.40f + 0.18f * b);
            const float way = rollOf(k.h, 5) < 0.5f ? -1.0f : 1.0f;
            if (rollOf(k.h, 4) < 0.27f) // one behind
                dune(c, x + way * W * (0.8f - 0.35f * a), y - H * 0.3f, W * 0.6f, H * (0.5f + 0.3f * b), k.h + 7);
            dune(c, x, y, W, H, k.h);
            return;
        }
        if (rollOf(k.h, 7) > 0.35f + 0.65f * deep) return; // hardly anything where the sand ends
        const float rest = rollOf(k.h, 6);
        if (rest < 0.26f && s > 0.93f) {
            cactus(c, x, y, (8.5f + 4.5f * a) * s, k.h);
            if (b > 0.7f) cactus(c, x + 7, y + 2, (5.5f + 2 * a) * s, k.h + 3);
        } else if (rest < 0.55f) {
            dryShrub(c, x, y, (3.8f + 2.2f * a) * s, 0x6e5530, k.h);
        } else if (rest < 0.80f) {
            const float w = (2.4f + 2.6f * a) * s;
            dryStone(c, x, y, w, w * (0.7f + 0.3f * b), 0xb49a70, k.h);
            if (b > 0.4f) dryStone(c, x + w * 1.4f, y + 1.2f, w * 0.55f, w * 0.4f, 0xb0956a, k.h + 1);
        }
    }

    // A rock tower with a flat top seen a little from above, steep layered walls and a skirt of scree. `W` is half its
    // top, `H` how high the top is.
    void tower(Canvas& c, float x, float y, float W, float H, std::uint32_t h) const {
        const float ry = W * 0.20f + 0.5f, scree = 0.26f + 0.14f * rollOf(h, 21),
                    flare = std::min(W * 0.55f, 7.0f) + 1.5f;
        const float corner = 0.05f + 0.4f * rollOf(h, 22), tilt = (rollOf(h, 23) - 0.5f) * 0.12f;
        const std::uint32_t rock = packed(mix(rgb(0xa8785b), rgb(0xb58c6e), rollOf(h, 24)));
        const float reach = W + flare + 3;
        oval(c, x + W * 0.35f + 1, y + ry * 0.4f, reach * 1.05f, reach * 0.24f + 1, 0x33201a, 0.42f, true);
        shaded(c, x - reach, y - H - ry - 3, x + reach, y + ry + 5, rock, [&](float px, float py) {
            const float dx = px - x, up = y - py - dx * tilt;
            // The top.
            const float rim = 1 + 0.32f * (noise(h + 1, 9 + dx / 4.0f, up > H ? 1.0f : 5.0f) - 0.5f);
            const float ox = dx / (W * rim), oy = (up - H) / (ry * rim), o = std::sqrt(ox * ox + oy * oy);
            const float onTop = (1 - o) * ry;
            // The wall: how high on it, as its foot curves toward the viewer.
            const float t = std::clamp(up / H, 0.0f, 1.0f);
            const float skirt = std::max(0.0f, 1 - t / scree);
            const float half =
                W * (1 + 0.07f * (1 - t)) + flare * std::pow(skirt, 1.5f) +
                (noise(h + 2, py / 2.6f, dx < 0 ? 0.0f : 7.0f) - 0.5f) * 1.8f * (t < 0.97f ? 1.0f : 0.3f);
            const float s = std::clamp(dx / half, -1.0f, 1.0f), curve = ry * std::sqrt(1 - s * s), v = up + curve;
            const float inWall = std::min(half - std::abs(dx), H - v + 0.8f);
            const float inside = std::max(inWall, onTop);
            const float foot = ramp(-1.5f, 3.5f, v + (noise(h + 5, px / 3, 3) - 0.5f) * 4);
            const float cover = std::clamp(inside + 0.5f, 0.0f, 1.0f) * foot;
            if (cover <= 0) return std::pair{0.0f, 0.0f};
            if (onTop > 0) {
                const float light = 1.19f - 0.10f * ox + (noise(h + 3, px / 3, py / 1.6f) - 0.5f) * 0.10f;
                const float lip = up > H ? ramp(0.1f, 1.0f, onTop) : 0.55f + 0.45f * ramp(0.0f, 0.7f, onTop);
                return std::pair{cover, kEdgeLight + (light - kEdgeLight) * lip};
            }
            // Lit on the left of its corner. Cracks run down it, layers across.
            const float turn = s - corner - (noise(h + 4, v / 4, 1) - 0.5f) * 0.35f;
            float light = turn < 0 ? 1.10f + 0.10f * s : 0.74f - 0.06f * s;
            const float cracks = noise(h + 6, 50 + s * (4 + W * 0.42f), v / 14);
            const float wall = ramp(scree * 0.8f, scree * 1.15f, t);
            light -= wall * 0.36f * ramp(0.36f, 0.16f, cracks);
            const float layer = noise(h + 7, (v + (noise(h + 8, px / 6, 2) - 0.5f) * 1.6f) / 2.7f, 1);
            light += (ramp(0.35f, 0.65f, layer) - 0.5f) * 0.27f * (0.35f + 0.65f * wall);
            light -= 0.22f * ramp(3.0f, 0.5f, H - v);                                            // under the lip
            light += (1 - wall) * (0.05f + (noise(h + 9, px / 1.8f, py / 1.8f) - 0.5f) * 0.22f); // scree
            const float hard = 0.35f + 0.65f * wall; // the scree's edge is softer
            const float edge = 1 - hard * (1 - ramp(0.3f, 1.5f, half - std::abs(dx)));
            return std::pair{cover, kEdgeLight + (light - kEdgeLight) * edge};
        });
    }

    // A spire: a leaning column with narrow waists, and often a wider stone left on top.
    void spire(Canvas& c, float x, float y, float W, float H, std::uint32_t h) const {
        const float lean = (rollOf(h, 21) - 0.5f) * 2.4f, hat = rollOf(h, 22) < 0.6f ? 0.45f : 0.0f;
        const std::uint32_t rock = packed(mix(rgb(0xa8785b), rgb(0xb58c6e), rollOf(h, 24)));
        dryShadow(c, x, y, W * 1.8f);
        shaded(c, x - W * 3 - 2, y - H - 2, x + W * 3 + 2, y + 3, rock, [&](float px, float py) {
            const float up = y - py, t = std::clamp(up / H, 0.0f, 1.0f), dx = px - x - lean * t;
            const float bulge = noise(h + 1, up / 3.2f, 1) - 0.5f;
            const float half = W * (1.12f - 0.42f * t + 0.5f * bulge + hat * ramp(0.76f, 0.82f, t)) +
                               W * 1.3f * std::pow(std::max(0.0f, 1 - t / 0.25f), 1.6f);
            const float s = dx / half;
            const float inside = std::min(half - std::abs(dx), H - up - 0.9f * s * s);
            const float cover = std::clamp(inside + 0.5f, 0.0f, 1.0f) * ramp(-1.8f, 1.8f, up + 1.2f * (1 - s * s));
            const float light = 1.18f - 0.46f * ramp(-0.15f, 0.35f, s) + 0.24f * bulge -
                                0.2f * hat * ramp(0.68f, 0.76f, t) * ramp(0.82f, 0.77f, t);
            return std::pair{cover, kEdgeLight + (light - kEdgeLight) * ramp(0.2f, 1.3f, inside)};
        });
    }

    // Toward a border the towers get lower and give way to stones and shrubs.
    void badlandsMark(Canvas& c, const Mark& k) const {
        const float kind = rollOf(k.h, 1), a = rollOf(k.h, 2), b = rollOf(k.h, 3), x = k.x, y = k.y, s = k.size;
        const float deep = ramp(0.84f, 0.99f, s), grown = 0.5f + 0.5f * deep;
        const float way = rollOf(k.h, 5) < 0.5f ? -1.0f : 1.0f;
        if (kind < 0.24f * deep) { // a mesa, with a lower step beside it or not
            const float W = (11 + 13 * a * a) * grown, H = (11 + 10 * b) * grown;
            if (rollOf(k.h, 4) < 0.45f) tower(c, x + way * W * 0.75f, y - 1.5f, W * 0.5f, H * 0.62f, k.h + 7);
            tower(c, x, y, W, H, k.h);
        } else if (kind < 0.40f * deep) { // a butte
            const float W = (4.5f + 4 * a) * grown, H = (13 + 9 * b) * grown;
            tower(c, x, y, W, H, k.h);
            if (rollOf(k.h, 4) < 0.35f) spire(c, x + way * (W + 7), y + 2, 2.2f * grown, H * 0.55f, k.h + 9);
        } else if (kind < 0.54f * deep) { // spires
            const float W = (2.2f + 1.2f * a) * grown, H = (11 + 8 * b) * grown;
            if (a > 0.3f) spire(c, x + way * W * 3, y - 2, W * 0.85f, H * 0.7f, k.h + 3);
            spire(c, x, y, W, H, k.h);
            if (b > 0.6f) spire(c, x - way * W * 2.8f, y + 1.5f, W * 0.8f, H * 0.42f, k.h + 4);
        } else if (rollOf(k.h, 6) < 0.45f) {
            const float w = (2.4f + 2.8f * a) * s;
            dryStone(c, x, y, w, w * (0.75f + 0.35f * b), 0xad7d5f, k.h);
            if (b > 0.35f) dryStone(c, x + way * w * 1.5f, y + 1.3f, w * 0.55f, w * 0.45f, 0xa67659, k.h + 1);
        } else if (rollOf(k.h, 6) < 0.75f) {
            dryShrub(c, x, y, (3.4f + 1.8f * a) * s, 0x5e4a2c, k.h);
        }
    }

    static constexpr std::uint32_t kColdShadow = 0x4d6f8c;
    // Whether a terrain really covers a spot, now that borders have wandered.
    bool lies(Ground ground, float x, float y) const {
        Weights w;
        Weights plain;
        weightsAt(x, y, w, plain);
        return w[static_cast<std::size_t>(ground)] > 0.9f;
    }

    // A boulder with a lit top left and a dark right face; `snow` is how much of its top is covered (0..1).
    void boulder(Canvas& c, float x, float y, float r, std::uint32_t rock, std::uint32_t h, float snow,
                 std::uint32_t shadow) const {
        const float tall = r * (0.72f + 0.3f * rollOf(h, 60)), my = y - tall * 0.62f;
        const float ridge = (rollOf(h, 61) - 0.35f) * r * 0.7f;
        oval(c, x + r * 0.5f, y + 0.3f, r * 1.3f, std::max(1.5f, r * 0.4f), shadow, 0.5f, true);
        const auto inside = [&](float px, float py) {
            const float dx = (px - x) / r, dy = (py - my) / tall, d = std::sqrt(dx * dx + dy * dy) + 0.001f;
            const float edge = 0.98f + 0.5f * (noise(h, 9 + dx / d * 1.9f, 9 + dy / d * 1.9f) - 0.5f);
            return std::min((edge - d) * std::min(r, tall), y + 0.6f - py); // flat at the foot
        };
        for (int pass = 0; pass < (snow > 0 ? 2 : 1); ++pass)
            shaded(c, x - r * 1.4f, my - tall * 1.4f, x + r * 1.4f, y + 2, pass == 0 ? rock : 0xeef3f6u,
                   [&](float px, float py) {
                       const float in = inside(px, py);
                       float cover = std::clamp(in + 0.5f, 0.0f, 1.0f);
                       if (cover <= 0) return std::pair{0.0f, 0.0f};
                       const float across = px - x - ridge - (py - my) * 0.35f, up = (my - py) / tall;
                       const float dark = ramp(-0.8f, 0.8f, across);
                       float light =
                           1.14f - 0.36f * dark + 0.16f * up + (noise(h + 4, px / 2.4f, py / 2.4f) - 0.5f) * 0.16f;
                       if (pass == 1) {
                           const float hem = 0.75f - snow * 1.15f + (noise(h + 6, px / 2.6f, 4) - 0.5f) * 0.6f;
                           cover *= std::clamp((up - hem) * tall + 0.5f, 0.0f, 1.0f);
                           light = 1.0f - 0.14f * dark;
                       }
                       return std::pair{cover, kEdgeLight + (light - kEdgeLight) * ramp(0.4f, 1.5f, in)};
                   });
    }

    // A conifer of the cold: narrow, with gaps between its boughs, bent by the wind, and with snow lying on it or not.
    void coldConifer(Canvas& c, const Mark& k, float w, float h, float bend, bool snow) const {
        const float x = k.x, y = k.y, tiers = std::clamp(h / 4.6f, 2.5f, 5.0f);
        oval(c, x + w * 0.55f, y + 0.4f, w * 1.25f, std::max(1.8f, w * 0.38f), snow ? kColdShadow : 0x262c20, 0.45f,
             true);
        trunk(c, x, y, 4, 1.5f);
        const float foot = y - 2, top = foot - h, lop = (rollOf(k.h, 9) - 0.5f) * 0.35f;
        const std::uint32_t leaf = leafOf(k, 0x44604a, 0x5b7050, 0x6c7a58);
        for (int pass = 0; pass < (snow ? 2 : 1); ++pass)
            shaded(c, x - w * 1.5f - 2, top - 1, x + w * 1.5f + 2 + std::abs(bend), foot + 3,
                   pass == 0 ? leaf : 0xf1f5f8u, [&](float px, float py) {
                       const float t = std::clamp((py - top) / h, 0.0f, 1.2f);
                       const float dx = px - x - bend * (1 - t) * (1 - t), out = std::abs(dx) / w;
                       const float step = std::max(0.0f, t * tiers - 0.4f * out), tier = step - std::floor(step);
                       const float grown = (std::floor(step) + 0.3f + 0.7f * tier) / tiers;
                       const float half = w * (dx < 0 ? 1 - lop : 1 + lop) * std::min(1.06f, grown * 1.05f) +
                                          (noise(k.h, py / 1.5f, dx < 0 ? 0.0f : 5.0f) - 0.5f) * 2.2f;
                       const float in =
                           std::min({half - std::abs(dx), (py - top) * 0.6f, foot + 1.6f - 1.4f * (1 - out) - py});
                       float cover = std::clamp(in + 0.5f, 0.0f, 1.0f);
                       if (cover <= 0) return std::pair{0.0f, 0.0f};
                       const float needles = noise(k.h + 9, px / 1.3f, py / 2.2f) - 0.5f;
                       const float dark = ramp(-0.35f, 0.5f, dx / w);
                       float light = 1.10f - 0.32f * dark - 0.40f * ramp(0.34f, 0.02f, tier) + 0.32f * needles;
                       if (pass == 1) { // on top of each bough, its tips stay green
                           cover *=
                               ramp(0.10f, 0.26f, tier) * ramp(0.86f, 0.68f, tier + needles * 0.35f + 0.10f * dark);
                           light = 1.02f - 0.20f * dark;
                       }
                       return std::pair{cover, kEdgeLight + (light - kEdgeLight) * ramp(0.4f, 1.4f, in)};
                   });
    }

    // A low shrub that the wind has pressed down toward the right: lumps of leaves, each lower than the last.
    void shrub(Canvas& c, float x, float y, float w, std::uint32_t leaf, std::uint32_t h) const {
        oval(c, x + w * 0.9f, y + 0.4f, w * 1.6f, 2.2f, 0x262c20, 0.45f, true);
        foliage(c, x + w * 1.45f, y - w * 0.26f, w * 0.55f, w * 0.34f, shade(leaf, 0.92), h + 2, 0.4f);
        foliage(c, x + w * 0.75f, y - w * 0.45f, w * 0.75f, w * 0.52f, shade(leaf, 0.97), h + 1, 0.35f);
        foliage(c, x, y - w * 0.62f, w * 0.8f, w * 0.72f, shade(leaf, 1.05), h, 0.35f);
    }

    void tundraMark(Canvas& c, const Mark& k) const {
        const float a = rollOf(k.h, 2), b = rollOf(k.h, 3), x = k.x, y = k.y, s = k.size;
        // Stones lie together in some stretches and shrubs grow in others; between them it's open.
        const float stony = fbm(m_.seed + 40, x / 70, y / 70) + (rollOf(k.h, 1) - 0.5f) * 0.5f;
        if (stony > 0.60f) {
            const float r = (3.0f + 4.6f * a * a) * s;
            const std::uint32_t rock = packed(mix(rgb(0x98978c), rgb(0xa9a493), b));
            if (b > 0.45f) boulder(c, x + r * 1.5f, y - r * 0.35f, r * 0.62f, rock, k.h + 1, 0, 0x2a2e24);
            boulder(c, x, y, r, rock, k.h, 0, 0x2a2e24);
            if (b > 0.7f) boulder(c, x - r * 1.1f, y + 1.6f, 1.5f * s, rock, k.h + 2, 0, 0x2a2e24);
        } else if (stony < 0.34f) {
            coldConifer(c, k, (3.2f + 1.4f * a) * s, (8 + 7 * b) * s, 2.0f + 3 * a, false);
        } else if (stony < 0.43f && s > 0.85f) {
            const std::uint32_t leaf = packed(mix(rgb(0x718050), rgb(0x8d875a), a));
            shrub(c, x, y, (4.2f + 1.6f * b) * s, leaf, k.h);
            if (a > 0.6f) shrub(c, x - 7 * s, y + 3.0f, (2.6f + 1.2f * a) * s, shade(leaf, 0.95), k.h + 7);
        }
    }

    // A drift: a long low back of snow, its right side in blue shade and its foot lost in the snow.
    void snowDrift(Canvas& c, const Mark& k) const {
        const float a = rollOf(k.h, 2), b = rollOf(k.h, 3), x = k.x, y = k.y;
        const float W = 14 + 20 * a * a, H = W * (0.24f + 0.10f * b), crest = 0.05f + 0.35f * rollOf(k.h, 4);
        oval(c, x + W * 0.45f, y - 0.2f, W * 0.95f, W * 0.17f, 0x7d9dba, 0.45f, true);
        // How far under the drift's top a spot is, and how much of the drift is there.
        const auto at = [&](float px, float py) {
            const float s = (px - x) / W, e = s < crest ? (crest - s) / (crest + 1) : (s - crest) / (1 - crest);
            const float high =
                H * (1 - std::pow(std::min(1.0f, e), s < crest ? 1.5f : 1.9f)) + (noise(k.h, px / 6, 1) - 0.5f) * 1.2f;
            const float under = (high - (y - py)) * (1 - 0.3f * e);
            return std::pair{under, std::clamp(under + 0.5f, 0.0f, 1.0f) * ramp(1.0f, 0.8f, e) *
                                        ramp(-2.5f, 3, y - py + (noise(k.h + 5, px / 6, 3) - 0.5f) * 3)};
        };
        const float x0 = x - W, x1 = x + W, y0 = y - H - 2, y1 = y + 4;
        shape(c, x0, y0, x1, y1, 0xf6f9fa, [&](float px, float py) { return at(px, py).second; });
        shape(c, x0, y0, x1, y1, 0xa3bfd8, [&](float px, float py) { // the lee, from the crest down toward the viewer
            const float s = (px - x) / W, down = 1 - (y - py) / H;
            const float bend = crest - 0.28f * down + (noise(k.h + 6, py / 3, 2) - 0.5f) * 0.12f;
            return at(px, py).second * 0.85f * ramp(bend - 0.05f, bend + 0.10f, s) * ramp(1.15f, 0.1f, s);
        });
        shape(c, x0, y0, x1, y1, 0x58789a, [&](float px, float py) { // its thin edge
            const auto [under, cover] = at(px, py);
            return cover * 0.8f * ramp(1.7f, 0.5f, under) * ramp(0.95f, 0.45f, std::abs(px - x) / W);
        });
    }

    void snowMark(Canvas& c, const Mark& k) const {
        const float a = rollOf(k.h, 2), b = rollOf(k.h, 3), x = k.x, y = k.y, s = k.size;
        if (!lies(Ground::Snow, x, y)) return;
        // Trees in loose groups, a boulder here and there, and open snow with drifts between.
        const float grove = fbm(m_.seed + 40, x / 55, y / 55) + (rollOf(k.h, 1) - 0.5f) * 0.35f;
        const float kind = rollOf(k.h, 7);
        if (grove > 0.62f) {
            const bool young = kind < 0.3f;
            coldConifer(c, k, (young ? 3.8f + a : 5.4f + 2.0f * a) * s, (young ? 10 + 4 * b : 17 + 8 * b) * s,
                        (a - 0.5f) * 1.6f, true);
        } else if (kind < 0.14f) {
            const float r = (3.0f + 3.4f * a) * s;
            if (b > 0.5f) boulder(c, x + r * 1.4f, y - r * 0.3f, r * 0.6f, 0x8d9096, k.h + 1, 0.55f, kColdShadow);
            boulder(c, x, y, r, 0x8d9096, k.h, 0.5f + 0.2f * b, kColdShadow);
        } else if (kind > 0.82f && s > 0.96f && lies(Ground::Snow, x - 14, y) && lies(Ground::Snow, x + 14, y)) {
            snowDrift(c, k);
        }
    }

    // A flat face with corners in order, lit by `light`, a little uneven.
    template <std::size_t N>
    void face(Canvas& c, const std::array<std::pair<float, float>, N>& at, std::uint32_t color, float light,
              std::uint32_t h) const {
        float x0 = at[0].first, x1 = x0, y0 = at[0].second, y1 = y0;
        for (const auto& [px, py] : at) {
            x0 = std::min(x0, px);
            x1 = std::max(x1, px);
            y0 = std::min(y0, py);
            y1 = std::max(y1, py);
        }
        shaded(c, x0 - 1, y0 - 1, x1 + 1, y1 + 1, color, [&](float px, float py) {
            float in = 9;
            for (std::size_t i = 0; i < N; ++i) {
                const auto& [ax, ay] = at[i];
                const auto& [bx, by] = at[(i + 1) % N];
                const float ex = bx - ax, ey = by - ay;
                in = std::min(in, (ex * (py - ay) - ey * (px - ax)) / std::max(0.001f, std::sqrt(ex * ex + ey * ey)));
            }
            const float low = (py - y0) / std::max(1.0f, y1 - y0); // darker toward its foot
            return std::pair{std::clamp(in + 0.6f, 0.0f, 1.0f),
                             light - 0.10f * low + (noise(h, px / 2.6f, py / 5) - 0.5f) * 0.12f};
        });
    }

    // A standing block of ice: a lit left face, a blue right one, a white broken top and a thin dark-blue edge.
    void iceBlock(Canvas& c, float x, float y, float w, float h, std::uint32_t id) const {
        const auto roll = [&](int n) { return rollOf(id, n) - 0.5f; };
        const float mid = x + w * 0.5f * roll(1), lean = w * 0.5f * roll(2), deep = w * 0.38f;
        using P = std::pair<float, float>;
        const P a{x - w, y - deep}, b{mid, y}, d{x + w, y - deep * 0.9f};
        const P aTop{x - w * 0.86f + lean, y - deep - h * (0.82f + 0.4f * roll(3))}, bTop{mid + lean, y - h * 0.86f},
            dTop{x + w * 0.84f + lean, y - deep - h * (0.76f + 0.5f * roll(4))},
            back{x + w * 0.3f * roll(5) + lean, y - h * (1.04f + 0.2f * roll(6)) - deep * 1.6f};
        oval(c, x + w * 0.8f, y - deep * 0.4f, w * 1.4f, std::max(1.6f, w * 0.42f), kColdShadow, 0.5f, true);
        const std::array<P, 6> edge = {a, aTop, back, dTop, d, b};
        for (std::size_t i = 0; i < edge.size(); ++i) {
            const auto& [px, py] = edge[i];
            const auto& [qx, qy] = edge[(i + 1) % edge.size()];
            line(c, px, py, qx, qy, 1.9f, 0x2f587a, 0.9f);
        }
        face(c, std::array<P, 4>{aTop, bTop, b, a}, 0xc6dfeb, 1.0f, id + 1);
        face(c, std::array<P, 4>{bTop, dTop, d, b}, 0x7fafcb, 1.0f, id + 2);
        face(c, std::array<P, 4>{aTop, back, dTop, bTop}, 0xf3f8fa, 1.02f, id + 3);
        line(c, bTop.first, bTop.second + 0.5f, b.first, b.second - 0.5f, 0.8f, 0xf3f8fa, 0.55f);
    }

    void iceMark(Canvas& c, const Mark& k) const {
        const float a = rollOf(k.h, 2), b = rollOf(k.h, 3), x = k.x, y = k.y, s = k.size;
        const float kind = rollOf(k.h, 1), rough = fbm(m_.seed + 40, x / 75, y / 75) + (kind - 0.5f) * 0.4f;
        if (rough < 0.50f || !lies(Ground::Ice, x, y)) return;
        for (int i = -1; i <= 1; ++i) { // not across a crevasse
            const Crevasse gap = crevasseAt({m_.seed, x + 14 * static_cast<float>(i), y - 3, 1, 0, 0});
            if (gap.off < gap.half + 9) return;
        }
        if (rollOf(k.h, 7) < 0.32f && s > 0.97f) { // a pressure ridge: small blocks pushed up in a line
            const float slope = (a - 0.5f) * 1.5f, half = 11 + 9 * b;
            constexpr int kBlocks = 7;
            for (int n = 0; n < kBlocks; ++n) {
                const int i = slope < 0 ? kBlocks - 1 - n : n; // the farther ones first
                const float t = 2 * static_cast<float>(i) / (kBlocks - 1) - 1, r = rollOf(k.h, 20 + i);
                const float big = (1.1f - 0.6f * t * t) * (0.55f + 1.1f * r * r);
                iceBlock(c, x + t * half + 4 * (rollOf(k.h, 40 + i) - 0.5f),
                         y + t * half * slope + 3 * (rollOf(k.h, 30 + i) - 0.5f), 4.2f * big, (3.5f + 6 * r) * big,
                         hashOf(k.h, i, 3));
            }
            return;
        }
        const float w = (3.6f + 3.2f * a) * s, h = (9 + 11 * b) * s;
        if (kind > 0.3f) iceBlock(c, x + w * 1.15f, y - w * 0.5f, w * 0.72f, h * 0.66f, k.h + 1);
        if (kind > 0.6f) iceBlock(c, x - w * 1.2f, y - w * 0.3f, w * 0.62f, h * 0.45f, k.h + 2);
        iceBlock(c, x, y, w, h, k.h);
    }

    // The middle of a small patch: little of the terrain a short way off on every side. It gets the one picture that
    // tells what the terrain is.
    bool aloneIn(const Mark& k) const {
        if (k.size < 0.8f) return false; // it's out on the next terrain
        for (int i = 0; i < 4; ++i) {
            const float dx = i == 0 ? 38.0f : i == 1 ? -38.0f : 0.0f, dy = i == 2 ? 38.0f : i == 3 ? -38.0f : 0.0f;
            Weights w;
            Weights plain;
            weightsAt(k.x + dx, k.y + dy, w, plain);
            if (plain[static_cast<std::size_t>(k.ground)] > 0.5f) return false;
        }
        return true;
    }

    // Lava creeping down from (x, y), a dark crust along a dull glow. `foot`: where the slope ends and it turns aside,
    // `way`: to the left (-1) or right. It runs thinner as it goes and dries up before the terrain does.
    void lava(Canvas& c, const Mark& k, float x, float y, float foot, float way, float width, float length) const {
        struct Bend {
            float x, y, width;
        };
        std::vector<Bend> path{{x, y, width * 0.7f}};
        constexpr float kStep = 2.5f;
        float left = 1; // how much of the terrain there still was at its scarcest
        for (float gone = 0; gone < length; gone += kStep) {
            const float turn = noise(k.h + 21, gone / 6, 4) - 0.5f;
            const bool slope = y < foot;
            x += kStep * (slope ? way * 0.25f + turn * 1.5f : way * 0.75f + turn * 1.1f);
            y += kStep * (slope ? 0.95f : 0.32f + turn * 2.1f);
            if (std::abs(x - k.x) > 42 || std::abs(y - k.y) > 42) break;
            Weights w;
            Weights plain;
            weightsAt(x, y, w, plain);
            left = std::min({left, plain[static_cast<std::size_t>(k.ground)], ramp(8, 24, coastAt(x, y))});
            const float swell = 0.55f + 0.9f * noise(k.h + 22, gone / 5, 1);
            const float now = width * swell * (1 - gone / length * 0.75f) * ramp(0.62f, 0.86f, left);
            if (now < 0.45f) break;
            path.push_back({x, y, now});
        }
        const auto pass = [&](std::uint32_t color, float more, float share, std::size_t end) {
            for (std::size_t i = 1; i < end; ++i)
                line(c, path[i - 1].x, path[i - 1].y, path[i].x, path[i].y, path[i].width * share + more, color, 1);
        };
        pass(0x241c1a, 1.9f, 1, path.size());
        pass(0x9c4420, 0, 1, path.size());
        pass(0xd67c34, -0.4f, 0.5f, path.size() * 3 / 5);
    }

    // A volcano standing on (x, y): hollow sides up to an open crater, seen a little from above, its left side lit.
    void volcano(Canvas& c, const Mark& k, float W, float H, float mouth, bool hot) const {
        const float x = k.x, y = k.y, top = y - H, bowl = std::max(1.3f, mouth * 0.36f);
        const float mid = x + (rollOf(k.h, 4) - 0.5f) * W * 0.3f;
        const float tip = (rollOf(k.h, 5) - 0.5f) * 0.3f; // the crater's rim is higher on one side
        const auto stands = [&](float px) {
            const float dx = px - mid, rim = std::abs(dx) / mouth;
            const float jag = (noise(k.h, px / 2.6f, 1) - 0.5f) * 2.6f;
            if (rim < 1) return H + bowl * std::sqrt(1 - rim * rim) + dx * tip + jag * 0.5f;
            const float reach = (dx < 0 ? mid - x + W : x + W - mid) - mouth;
            const float t = std::min(1.0f, (std::abs(dx) - mouth) / reach);
            return (H + (dx < 0 ? -mouth : mouth) * tip) * std::pow(1 - t, 1.45f) +
                   jag * std::min(1.0f, 2.5f * (1 - t));
        };
        oval(c, x + W * 0.45f, y - 0.3f, W * 1.05f, W * 0.24f, 0x14100f, 0.5f, true);
        const float slant = (rollOf(k.h, 6) - 0.2f) * W * 0.4f, turns = 1.7f + 0.9f * rollOf(k.h, 7);
        const auto ridgeAt = [&](float py) {
            const float down = std::clamp((py - top) / H, 0.0f, 1.0f);
            return mid + mouth * 0.25f + slant * down +
                   (noise(k.h + 2, py / 5, 2) - 0.5f) * 5 * std::min(1.0f, down * 3);
        };
        const auto side = [&](bool lit, std::uint32_t rock) {
            shaded(c, x - W * 1.05f, top - bowl - 4, x + W * 1.05f, y + 4, rock, [&](float px, float py) {
                const float s = std::abs(px - x) / W;
                if (s >= 1) return std::pair{0.0f, 0.0f};
                const float up = y - py, inside = (stands(px) - up) * 0.62f;
                float cover = std::clamp(inside + 0.5f, 0.0f, 1.0f) *
                              ramp(-3.0f, 3.0f, up + (noise(k.h + 5, px / 4, 3) - 0.5f) * 4) * ramp(1.0f, 0.88f, s);
                const float across = px - ridgeAt(py);
                if (lit) cover *= std::clamp(0.5f - across, 0.0f, 1.0f);
                if (cover <= 0) return std::pair{0.0f, 0.0f};
                // Gullies fan out from the crater.
                const float down = std::clamp((py - top) / H, 0.05f, 1.0f);
                const float fan = std::abs(across) / (mouth + (W - mouth) * down) * turns +
                                  (noise(k.h + 7, px / 8, py / 9) - 0.5f) * 0.8f;
                const float flank = fan - std::floor(fan);
                const float gully = ramp(0.18f, 0.03f, flank) * ramp(0.12f, 0.35f, down) * (fan > 0.9f ? 0.32f : 0);
                const float grain = (noise(k.h + 9, px / 1.7f, py / 2.4f) - 0.5f) * 0.16f;
                float light = (lit ? 1.18f - 0.28f * flank : 0.80f + 0.18f * flank) + grain - gully - 0.08f * down;
                light -= 0.25f * std::clamp(1.0f - std::abs(across), 0.0f, 1.0f);
                return std::pair{cover, kEdgeLight + (light - kEdgeLight) * ramp(0.4f, 1.6f, inside)};
            });
        };
        const float warm = rollOf(k.h, 8);
        side(false, packed(mix(rgb(0x544843), rgb(0x4f4948), warm)));
        side(true, packed(mix(rgb(0x7f6f64), rgb(0x776e69), warm)));
        // Into the crater: its far wall, and the glow deep in it.
        oval(c, mid, top, mouth - 0.6f, bowl, 0x1d1615, 1);
        if (hot) {
            oval(c, mid, top + bowl * 0.15f, mouth * 0.72f, bowl * 0.7f, 0xb04c20, 1);
            oval(c, mid - mouth * 0.1f, top + bowl * 0.3f, mouth * 0.42f, std::max(0.7f, bowl * 0.36f), 0xe08c3c, 1);
        }
    }

    // A thin thread of smoke, drifting off with the wind.
    void smoke(Canvas& c, const Mark& k, float x, float y, float height) const {
        constexpr int kPuffs = 14;
        for (int i = 0; i < kPuffs; ++i) {
            const float t = static_cast<float>(i) / (kPuffs - 1), r = 1.5f + 2.6f * t;
            const float drift = t * t * height * 0.55f + (noise(k.h + 31, t * 3.2f, 6) - 0.5f) * 5 * t;
            oval(c, x + drift, y - t * height, r, r * 0.9f, 0xa89f99, 0.55f * (1 - t * 0.85f), true);
        }
    }

    // A splinter of rock on (x, y): straight sides up to a broken tip, one face to the light and one away from it.
    void shard(Canvas& c, float x, float y, float w, float h, float lean, std::uint32_t rock,
               std::uint32_t salt) const {
        const float tip = x + lean, cut = 0.10f + 0.16f * rollOf(salt, 1), fold = (rollOf(salt, 2) - 0.35f) * w * 0.8f;
        const float left = w * (0.8f + 0.4f * rollOf(salt, 3)), right = w * (0.8f + 0.4f * rollOf(salt, 4));
        shaded(c, std::min(x, tip) - w * 1.3f - 1, y - h - 2, std::max(x, tip) + w * 1.3f + 1, y + 2, rock,
               [&](float px, float py) {
                   const float up = (y - py) / h, bulge = 1 - up * (0.65f + 0.35f * up);
                   const float mid = x + lean * up, dx = px - mid;
                   const float half = (dx < 0 ? left : right) * bulge + 0.35f;
                   const float lid = (1 - cut + cut * (dx / w + 0.5f) - up) * h; // the tip is broken off aslant
                   const float inside = std::min(half - std::abs(dx), lid);
                   const float cover = std::clamp(inside + 0.5f, 0.0f, 1.0f) *
                                       std::clamp(y + 0.9f - 0.8f * std::abs(dx) / w - py, 0.0f, 1.0f);
                   if (cover <= 0) return std::pair{0.0f, 0.0f};
                   const bool away = dx > fold * (1 - up);
                   const float light = (away ? 0.72f : 1.18f) + (noise(salt, px / 1.8f, py / 2.4f) - 0.5f) * 0.16f;
                   return std::pair{cover, kEdgeLight + (light - kEdgeLight) * ramp(0.2f, 1.3f, inside)};
               });
    }
    // One to three of them, leaning apart.
    void shards(Canvas& c, const Mark& k, float w, float h, std::uint32_t rock) const {
        const float way = rollOf(k.h, 13) < 0.5f ? -1.0f : 1.0f, many = rollOf(k.h, 14), x = k.x, y = k.y;
        footShadow(c, x, y, w * 1.5f);
        if (many > 0.3f) shard(c, x + way * w * 1.15f, y - 0.8f, w * 0.75f, h * 0.68f, way * w * 0.5f, rock, k.h + 1);
        shard(c, x, y, w, h, (rollOf(k.h, 15) - 0.4f) * w, rock, k.h + 2);
        if (many > 0.65f)
            shard(c, x - way * w * 1.1f, y + 1.2f, w * 0.7f, h * 0.42f, -way * w * 0.3f, shade(rock, 1.05), k.h + 3);
    }

    // What fire or drought left of a tree: a short stem, splintered where it broke.
    void stump(Canvas& c, const Mark& k, float w, float h, std::uint32_t wood) const {
        const float x = k.x, y = k.y, lean = (rollOf(k.h, 15) - 0.5f) * 0.4f, high = rollOf(k.h, 16);
        footShadow(c, x, y, w * 1.6f);
        shaded(c, x - w * 2 - h * 0.3f, y - h * 1.2f - 1, x + w * 2 + h * 0.3f, y + 2, wood, [&](float px, float py) {
            const float up = (y - py) / h, dx = px - x - lean * (y - py), s = dx / w;
            const float half = w * (1 + 0.55f * ramp(0.35f, -0.1f, up)); // it widens into its roots
            const float splinter =
                (1 - 0.22f * std::abs(s - (high - 0.5f) * 1.6f) - 0.4f * noise(k.h, px * 0.9f, 2) - up) * h;
            const float inside = std::min({half - std::abs(dx), splinter + 1, y + 1.2f - py});
            const float cover = std::clamp(inside + 0.5f, 0.0f, 1.0f);
            const float light =
                1.12f - 0.30f * ramp(-0.4f, 0.8f, s) + (noise(k.h + 4, px / 0.9f, py / 5) - 0.5f) * 0.3f;
            return std::pair{cover, kEdgeLight + (light - kEdgeLight) * ramp(0.2f, 1.2f, inside)};
        });
    }

    void volcanicMark(Canvas& c, const Mark& k) const {
        const float kind = rollOf(k.h, 1), a = rollOf(k.h, 2), b = rollOf(k.h, 3), s = k.size;
        const float way = rollOf(k.h, 10) < 0.5f ? -1.0f : 1.0f;
        const float slide = (rollOf(k.h, 4) - 0.5f) * 0.3f; // how far off its middle a volcano's crater is
        if (kind < 0.17f && s > 0.95f) {
            const float W = (17 + 9 * a) * s, H = (19 + 12 * b) * s, mouth = W * (0.16f + 0.07f * a);
            const bool hot = rollOf(k.h, 11) < 0.75f;
            volcano(c, k, W, H, mouth, hot);
            const float mid = k.x + slide * W;
            if (hot) lava(c, k, mid + way * mouth * 0.3f, k.y - H + mouth * 0.36f, k.y + 1, way, 2.0f, H + 26 + 18 * b);
            smoke(c, k, mid, k.y - H - 1, 14 * s);
        } else if ((kind < 0.42f && s > 0.85f) || aloneIn(k)) { // a vent, low and wide open
            const float W = (8.5f + 5 * a) * s, H = (6 + 6 * b) * s, mouth = W * (0.25f + 0.08f * b);
            const bool alone = kind >= 0.42f, hot = alone || rollOf(k.h, 11) < 0.5f;
            volcano(c, k, W, H, mouth, hot);
            const float mid = k.x + slide * W;
            if (hot && !alone && b > 0.62f && s > 0.9f)
                lava(c, k, mid + way * mouth * 0.3f, k.y - H + mouth * 0.36f, k.y + 1, way, 1.5f, H + 16 + 14 * a);
            if (alone || !hot) smoke(c, k, mid, k.y - H - 0.5f, 9 * s);
        } else if (s < 0.8f || fbm(m_.seed + 34, k.x / 36, k.y / 36) < 0.44f) {
            return; // the small things stand in groups, and not out on the next terrain
        } else if (kind < 0.80f) {
            shards(c, k, (3.0f + 2.4f * a) * s, (6 + 8 * b) * s, a < 0.5f ? 0x655b57 : 0x6e625a);
        } else {
            stump(c, k, (1.8f + 0.7f * a) * s, (5 + 5 * b) * s, 0x5e4c40);
        }
    }

    // A dead tree: a crooked bare stem and a few broken boughs.
    void deadTree(Canvas& c, const Mark& k) const {
        const float a = rollOf(k.h, 2), b = rollOf(k.h, 3), s = k.size, h = (14 + 11 * a) * s,
                    thick = (2.1f + 1.0f * b) * s;
        struct Limb {
            float x0, y0, x1, y1, width;
        };
        std::vector<Limb> limbs;
        const float lean = (rollOf(k.h, 15) - 0.5f) * 0.7f;
        const auto stemAt = [&](float t) { // where the stem is at a part of its height
            return std::pair{k.x + lean * h * t + (noise(k.h, t * 3, 5) - 0.5f) * 5 * s * std::min(1.0f, t * 3),
                             k.y - h * t};
        };
        constexpr int kParts = 5;
        for (int i = 0; i < kParts; ++i) {
            const float t = static_cast<float>(i) / kParts;
            const auto [x0, y0] = stemAt(t);
            const auto [x1, y1] = stemAt(t + 1.0f / kParts);
            limbs.push_back({x0, y0, x1, y1, thick * (1 - 0.72f * t)});
        }
        const int boughs = 2 + static_cast<int>(rollOf(k.h, 17) * 3.99f);
        float way = b < 0.5f ? -1.0f : 1.0f;
        for (int i = 0; i < boughs; ++i, way = -way) {
            const float t = 0.38f + 0.52f * (static_cast<float>(i) + rollOf(k.h, 20 + i)) / static_cast<float>(boughs);
            const float len = h * (0.14f + 0.36f * rollOf(k.h, 30 + i)) * (1.3f - 0.6f * t);
            const float rise = 0.1f + 1.3f * rollOf(k.h, 40 + i);
            const auto [x, y] = stemAt(t);
            const float mx = x + way * len * 0.8f, my = y - len * rise * 0.45f;
            limbs.push_back({x, y, mx, my, thick * 0.5f});
            limbs.push_back({mx, my, mx + way * len * 0.3f, my - len * (0.45f + 0.4f * rise), thick * 0.26f});
            if (rollOf(k.h, 50 + i) < 0.5f)
                limbs.push_back({mx, my, mx + way * len * 0.55f, my + len * 0.05f, thick * 0.22f});
        }
        footShadow(c, k.x, k.y, 4.5f * s);
        const std::uint32_t wood = packed(mix(rgb(0x7a6852), rgb(0x8f816c), rollOf(k.h, 6)));
        for (const auto& l : limbs) line(c, l.x0, l.y0, l.x1, l.y1, l.width + 1.15f, 0x2c2419, 0.95f);
        for (const auto& l : limbs) line(c, l.x0, l.y0, l.x1, l.y1, l.width, shade(wood, 0.72), 1);
        for (const auto& l : limbs)
            line(c, l.x0 - 0.35f, l.y0 - 0.2f, l.x1 - 0.35f, l.y1 - 0.2f, l.width * 0.55f, shade(wood, 1.12), 1);
    }

    // A boulder, or two halves of one: flat faces, the upper left ones lit.
    void boulder(Canvas& c, float x, float y, float rx, float ry, std::uint32_t rock, std::uint32_t salt) const {
        const float mid = y - ry * 0.72f, fold = (rollOf(salt, 1) - 0.3f) * 0.6f;
        shaded(c, x - rx * 1.25f - 1, mid - ry * 1.25f - 1, x + rx * 1.25f + 1, y + 2, rock, [&](float px, float py) {
            const float dx = (px - x) / rx, dy = (py - mid) / ry, d = std::sqrt(dx * dx + dy * dy) + 0.001f;
            const float edge = 0.98f + 0.42f * (noise(salt, 9 + dx / d * 1.9f, 9 + dy / d * 1.9f) - 0.5f);
            const float inside = std::min((edge - d) * std::min(rx, ry), y + 0.8f - 0.9f * dx * dx - py);
            const float cover = std::clamp(inside + 0.5f, 0.0f, 1.0f);
            if (cover <= 0) return std::pair{0.0f, 0.0f};
            const float brow = -0.25f + 0.45f * dx + 0.25f * fold; // where the top bends down to the front
            float light = dy < brow ? 1.22f : dx < fold + 0.3f * dy ? 1.0f : 0.74f;
            light += (noise(salt + 1, px / 1.9f, py / 1.9f) - 0.5f) * 0.16f;
            return std::pair{cover, kEdgeLight + (light - kEdgeLight) * ramp(0.2f, 1.3f, inside)};
        });
    }

    // The ribs of something big, half sunk in the dust.
    void ribs(Canvas& c, const Mark& k) const {
        const float s = k.size, way = rollOf(k.h, 13) < 0.5f ? -1.0f : 1.0f;
        const int many = 4 + static_cast<int>(rollOf(k.h, 14) * 2.99f);
        const float gap = 3.4f * s, start = -static_cast<float>(many - 1) / 2;
        footShadow(c, k.x, k.y, gap * static_cast<float>(many) * 0.5f);
        for (int i = 0; i < many; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(many - 1);
            const float broken = rollOf(k.h, 20 + i) < 0.25f ? 0.55f : 1.0f;
            const float h = (5.5f + 6 * std::sin(0.5f + 2.1f * t)) * s,
                        x = k.x + (start + static_cast<float>(i)) * gap * way;
            const float y = k.y + (t - 0.5f) * 2.4f;
            for (int pass = 0; pass < 2; ++pass) {
                const float more = pass == 0 ? 1.7f : 0.0f;
                const std::uint32_t color = pass == 0 ? 0x352b1f : 0xbfb396;
                float px = x, py = y;
                constexpr int kParts = 6;
                for (int j = 1; j <= kParts; ++j) {
                    const float u = static_cast<float>(j) / kParts;
                    if (u > broken) break;
                    const float nx = x + way * h * (0.75f * u * u - 0.35f * u), ny = y - h * std::sin(u * 1.75f);
                    line(c, px, py, nx, ny, (1.5f - 0.7f * u) * s + more, color, 1);
                    px = nx;
                    py = ny;
                }
            }
        }
    }

    void wastelandMark(Canvas& c, const Mark& k) const {
        const float kind = rollOf(k.h, 1), a = rollOf(k.h, 2), b = rollOf(k.h, 3), s = k.size;
        const std::uint32_t rock = packed(mix(rgb(0x92866f), rgb(0xa0978a), rollOf(k.h, 6)));
        if (kind < 0.36f || aloneIn(k)) {
            deadTree(c, k);
        } else if (s < 0.8f) {
            return; // the small things don't stray onto the next terrain
        } else if (kind < 0.48f) {
            stump(c, k, (2.0f + 0.9f * a) * s, (4.5f + 4 * b) * s, 0x857259);
        } else if (kind < 0.68f) { // broken: a piece has come off
            const float rx = (3.8f + 3.2f * a) * s, ry = rx * (0.68f + 0.2f * b), way = b < 0.5f ? -1.0f : 1.0f;
            footShadow(c, k.x, k.y, rx * 1.2f);
            boulder(c, k.x, k.y, rx, ry, rock, k.h + 1);
            if (a > 0.35f) boulder(c, k.x + way * rx * 1.25f, k.y + 1.4f, rx * 0.45f, ry * 0.45f, rock, k.h + 2);
        } else if (kind < 0.84f) {
            shards(c, k, (3.4f + 2 * a) * s, (4.5f + 5 * b) * s, rock);
        } else if (kind < 0.87f && s > 0.9f) {
            ribs(c, k);
        } else { // dry stalks
            for (int i = -2; i <= 2; ++i) {
                const float at = static_cast<float>(i);
                line(c, k.x + at * 1.1f, k.y, k.x + at * 2.1f, k.y - (3 + 3 * rollOf(k.h, 60 + i)) * s, 1, 0x5f5138,
                     0.75f);
            }
        }
    }

    void paintedMark(Canvas& c, const Mark& k) const {
        switch (k.ground) {
        case Ground::Grass: grassMark(c, k); break;
        case Ground::Forest:
        case Ground::PineForest:
        case Ground::MixedWoods:
            if (isConifer(k, (rollOf(k.h, 11) - 0.5f) * 0.4f))
                conifer(c, k);
            else
                leafyTree(c, k);
            break;
        case Ground::Jungle: jungleTree(c, k); break;
        case Ground::Savanna: savannaMark(c, k); break;
        case Ground::Swamp: swampMark(c, k); break;
        case Ground::Hills: hill(c, k); break;
        case Ground::Rock: mountain(c, k); break;
        case Ground::Tundra: tundraMark(c, k); break;
        case Ground::Wasteland: wastelandMark(c, k); break;
        case Ground::Farmland: farmlandMark(c, k); break;
        case Ground::Desert: desertMark(c, k); break;
        case Ground::Badlands: badlandsMark(c, k); break;
        case Ground::Snow: snowMark(c, k); break;
        case Ground::Ice: iceMark(c, k); break;
        case Ground::Volcanic: volcanicMark(c, k); break;
        }
    }

    void inkMark(Canvas& c, const Mark& k) const {
        const float u = unitOf(k.h * 40503u >> 4), v = unitOf(k.h * 69069u >> 9), x = k.x, y = k.y;
        const float w = 1.25f;
        const auto pen = [&](float x0, float y0, float x1, float y1, float a = 0.9f) {
            line(c, x + x0, y + y0, x + x1, y + y1, w, kInk, a);
        };
        // The upper part of an oval, from one side to the other.
        const auto arc = [&](float cx, float cy, float rx, float ry, float a = 0.9f) {
            float px = cx - rx, py = cy;
            for (int i = 1; i <= 8; ++i) {
                const float t = 3.14159f * static_cast<float>(i) / 8;
                const float qx = cx - rx * std::cos(t), qy = cy - ry * std::sin(t);
                pen(px, py, qx, qy, a);
                px = qx;
                py = qy;
            }
        };
        // Paper under it, so what's behind doesn't show through.
        const auto paper = [&](float cx, float cy, float rx, float ry, std::uint32_t color) {
            oval(c, x + cx, y + cy, rx, ry, color, 1);
        };
        switch (k.ground) {
        case Ground::Grass:
        case Ground::Swamp: {
            const float tall = k.ground == Ground::Swamp ? 7 : 5;
            pen(0, 0, 0, -tall - u * 2);
            pen(-2.5f, 0, -4, -tall + 1);
            pen(2.5f, 0, 4, -tall + 1);
            if (k.ground == Ground::Swamp) {
                pen(-9, 1, 9, 1, 0.8f);
                pen(-4 + u * 6, 4, 6 + u * 6, 4, 0.6f);
            }
            break;
        }
        case Ground::Forest:
        case Ground::PineForest:
        case Ground::MixedWoods: {
            const auto leafy = [&] { // a scalloped crown, shaded on its right
                const float r = (6.5f + u * 3) * k.size;
                pen(-0.8f, r * 0.7f, -0.8f, r + 4);
                pen(0.9f, r * 0.7f, 0.9f, r + 4);
                const int n = 7;
                paper(0, 0, r * 0.98f, r * 0.86f, 0xd2cc9b);
                for (int i = 0; i < n; ++i) {
                    const float a = 6.28318f * (static_cast<float>(i) + unitOf(k.h >> 5)) / n;
                    const float bx = std::cos(a) * r * 0.72f, by = std::sin(a) * r * 0.6f, br = r * 0.42f;
                    float ox = 0, oy = 0;
                    for (int s = 0; s <= 6; ++s) {
                        const float q = a - 1.25f + 2.5f * static_cast<float>(s) / 6;
                        const float qx = bx + std::cos(q) * br, qy = by + std::sin(q) * br;
                        if (s) pen(ox, oy, qx, qy);
                        ox = qx;
                        oy = qy;
                    }
                }
                for (int i = 0; i < 3; ++i) {
                    const float f = static_cast<float>(i);
                    pen(r * (0.25f + 0.2f * f), r * (0.5f - 0.05f * f), r * (0.45f + 0.18f * f),
                        r * (0.05f - 0.12f * f), 0.55f);
                }
            };
            const auto fir = [&] {
                const float w2 = (4.6f + u * 1.4f) * k.size, h = (14 + v * 5) * k.size;
                triangle(c, x - w2, x + w2, x, y - h + 4, y + 4, 0xccc896, 1);
                pen(0, 4, 0, 7);
                for (int s = -1; s <= 1; s += 2) {
                    float ox = 0, oy = 4 - h;
                    for (int i = 1; i <= 3; ++i) {
                        const float f = static_cast<float>(i) / 3, sx = static_cast<float>(s);
                        pen(ox, oy, sx * w2 * (0.25f + 0.75f * f), 4 - h * (1 - f));
                        ox = sx * w2 * (0.25f + 0.75f * f) * 0.5f;
                        oy = 4 - h * (1 - f) - 0.6f;
                        pen(sx * w2 * (0.25f + 0.75f * f), 4 - h * (1 - f), ox, oy);
                    }
                }
                for (int i = 1; i <= 3; ++i) {
                    const float f = static_cast<float>(i) / 3;
                    pen(w2 * 0.12f, 4 - h * (1.12f - f), w2 * (0.1f + 0.5f * f), 3 - h * (1 - f), 0.55f);
                }
            };
            if (isConifer(k, (v - 0.5f) * 0.35f))
                fir();
            else
                leafy();
            break;
        }
        case Ground::Jungle: {
            const float r = (5 + u * 2) * k.size;
            pen(0, r * 0.6f, 0, r + 4);
            paper(0, -1, r * 1.35f, r, 0xc3cc97);
            arc(-r * 0.75f, 1, r * 0.6f, r * 0.8f);
            arc(r * 0.75f, 1, r * 0.6f, r * 0.8f);
            arc(0, -r * 0.35f, r * 0.75f, r * 0.8f);
            pen(-r * 1.3f, 1, r * 1.3f, 1, 0.7f);
            break;
        }
        case Ground::Savanna:
            if (v < 0.55f) {
                pen(0, 0, 0, -8);
                pen(0, -5, 4, -8, 0.7f);
                paper(0, -10, 8, 2.6f, 0xe0cf96);
                arc(0, -8.5f, 8, 4);
                pen(-8, -8.5f, 8, -8.5f);
            } else {
                for (int i = -1; i <= 1; ++i)
                    pen(static_cast<float>(i) * 2, 0, static_cast<float>(i) * 3.4f, -4.5f, 0.7f);
            }
            break;
        case Ground::Hills: {
            const float r = (11 + u * 5) * k.size, h = r * 0.62f;
            paper(0, 0, r - 0.5f, h - 0.5f, 0xddcf9f);
            arc(0, 0, r, h);
            for (int i = 0; i < 4; ++i) {
                const float t = 0.35f + 0.16f * static_cast<float>(i);
                pen(r * t, -h * std::sqrt(1 - t * t) + 1.5f, r * t + 1.5f, -h * std::sqrt(1 - t * t) + 5 + u * 2,
                    0.55f);
            }
            break;
        }
        case Ground::Rock:
        case Ground::Volcanic: {
            const bool cone = k.ground == Ground::Volcanic;
            const float r = (cone ? 13 + u * 3 : 9 + u * 4) * k.size, h = (cone ? 13 + v * 3 : 13 + v * 7) * k.size;
            const float top = cone ? 3.5f : 0;
            triangle(c, x - r, x + r, x, y - h, y, cone ? 0xc4b19b : 0xd8c9a4, 1);
            pen(-r, 0, -top, -h);
            pen(r, 0, top, -h);
            for (int i = 0; i < 5; ++i) {
                const float t = 0.2f + 0.17f * static_cast<float>(i);
                pen(top + (r - top) * t, -h * (1 - t), top + (r - top) * t * 0.35f, -h * (1 - t) + 4 + t * 2, 0.7f);
            }
            if (cone) {
                arc(0, -h, top, 1.5f);
                pen(-top, -h, 0, -h + 1.5f);
                pen(0, -h + 1.5f, top, -h);
                pen(0, -h - 3, 1.5f, -h - 6, 0.6f);
                pen(1.5f, -h - 6, 0, -h - 9, 0.5f);
            }
            break;
        }
        case Ground::Desert:
            if (v < 0.10f)
                arc(0, 0, 9 + u * 5, 3.5f, 0.65f);
            else
                oval(c, x, y, 0.95f, 0.95f, kInk, 0.65f);
            break;
        case Ground::Badlands: {
            const float r = 11 + u * 5, h = 9 + v * 5;
            shape(c, x - r, y - h, x + r, y, 0xdfb68c, [](float, float) { return 1.0f; });
            pen(-r - 2, 0, -r + 1.5f, -h);
            pen(r + 2, 0, r - 1.5f, -h);
            pen(-r + 1.5f, -h, r - 1.5f, -h);
            pen(-r, -h * 0.6f, r * 0.3f, -h * 0.6f, 0.5f);
            for (int i = 0; i < 3; ++i) {
                const float t = r * (0.35f + 0.25f * static_cast<float>(i));
                pen(t, -h + 1, t, -h * 0.25f, 0.6f);
            }
            break;
        }
        case Ground::Tundra:
            if (v < 0.5f)
                pen(-3, 0, 3 + u * 3, 0, 0.6f);
            else
                for (int i = -1; i <= 1; ++i)
                    oval(c, x + static_cast<float>(i) * 3.2f, y - (i == 0 ? 2.0f : 0.0f), 0.9f, 0.9f, kInk, 0.65f);
            break;
        case Ground::Snow:
            pen(-3, 0, 3, 0, 0.55f);
            pen(-1.5f, -2.6f, 1.5f, 2.6f, 0.55f);
            pen(1.5f, -2.6f, -1.5f, 2.6f, 0.55f);
            break;
        default: break;
        }
    }

    const WorldPaint& m_;
    PaintRect r_;
    int c0_ = 0, r0_ = 0, w_ = 0, h_ = 0; // the cells around the piece
    std::vector<float> coast_;
    std::vector<int> here_;                             // terrains near it
    std::array<std::vector<float>, kGroundCount> near_; // and how much of each, spread out
};

std::size_t cellAt(const WorldPaint& m, int col, int row) {
    return static_cast<std::size_t>(row) * static_cast<std::size_t>(m.cols) + static_cast<std::size_t>(col);
}

// What to draw again after the cells in a box changed: edges wander, a coast glows and little pictures reach over.
constexpr int kRedraw = 216;
PaintRect redraw(const WorldPaint& m, int c0, int r0, int c1, int r1) {
    if (c1 < c0 || r1 < r0) return {};
    const int x0 = std::max(0, c0 * kPaintCell - kRedraw), y0 = std::max(0, r0 * kPaintCell - kRedraw);
    const int x1 = std::min(m.width, (c1 + 1) * kPaintCell + kRedraw),
              y1 = std::min(m.height, (r1 + 1) * kPaintCell + kRedraw);
    return {x0, y0, x1 - x0, y1 - y0};
}

// Calls `dab` with every cell within `radius` pixels of a spot and how far it is from it (0 to 1).
PaintRect eachCell(WorldPaint& m, double x, double y, double radius, const std::function<void(int, int, double)>& dab) {
    radius = std::max(1.0, radius);
    const auto cell = [](double v) { return static_cast<int>(std::floor(v / kPaintCell)); };
    const int c0 = std::max(0, cell(x - radius)), c1 = std::min(m.cols - 1, cell(x + radius));
    const int r0 = std::max(0, cell(y - radius)), r1 = std::min(m.rows - 1, cell(y + radius));
    for (int r = r0; r <= r1; ++r)
        for (int c = c0; c <= c1; ++c) {
            const double d = std::hypot((c + 0.5) * kPaintCell - x, (r + 0.5) * kPaintCell - y) / radius;
            if (d < 1) dab(c, r, d);
        }
    return redraw(m, c0, r0, c1, r1);
}

// The terrains a varied brush mixes in, from two noises (0..1): patches of the first, fewer of the second.
Ground companion(Ground ground, float first, float second) {
    static constexpr std::array<std::pair<Ground, Ground>, kGroundCount> kWith = {{
        {Ground::Forest, Ground::Hills},     // grass
        {Ground::Grass, Ground::Hills},      // forest
        {Ground::Swamp, Ground::Grass},      // jungle
        {Ground::Grass, Ground::Hills},      // savanna
        {Ground::Grass, Ground::Forest},     // farmland
        {Ground::Grass, Ground::Forest},     // swamp
        {Ground::Grass, Ground::Rock},       // hills
        {Ground::Hills, Ground::Snow},       // rock
        {Ground::Badlands, Ground::Savanna}, // desert
        {Ground::Desert, Ground::Rock},      // badlands
        {Ground::Snow, Ground::Rock},        // tundra
        {Ground::Tundra, Ground::Ice},       // snow
        {Ground::Snow, Ground::Snow},        // ice
        {Ground::Rock, Ground::Wasteland},   // volcanic
        {Ground::Badlands, Ground::Rock},    // wasteland
        {Ground::Grass, Ground::Rock},       // pine forest
        {Ground::Grass, Ground::Hills},      // mixed woods
    }};
    const auto& with = kWith[static_cast<std::size_t>(ground)];
    return first < 0.33f ? with.first : second < 0.22f ? with.second : ground;
}

constexpr int kBlock = 32; // cells a side of an undo block

} // namespace

const GroundInfo& groundInfo(Ground ground) { return kGrounds[static_cast<std::size_t>(ground)]; }

PaintRect PaintRect::joined(const PaintRect& o) const {
    if (empty()) return o;
    if (o.empty()) return *this;
    const int x0 = std::min(x, o.x), y0 = std::min(y, o.y);
    return {x0, y0, std::max(x + w, o.x + o.w) - x0, std::max(y + h, o.y + o.h) - y0};
}

WorldPaint newWorldPaint(int width, int height, std::uint32_t seed) {
    WorldPaint m;
    m.width = std::clamp(width, 64, 8192);
    m.height = std::clamp(height, 64, 8192);
    m.seed = seed;
    m.cols = (m.width + kPaintCell - 1) / kPaintCell;
    m.rows = (m.height + kPaintCell - 1) / kPaintCell;
    m.land.assign(static_cast<std::size_t>(m.cols) * static_cast<std::size_t>(m.rows), 0);
    return m;
}

PaintRect paintLand(WorldPaint& map, double x, double y, double radius, bool sea) {
    return eachCell(map, x, y, radius, [&](int c, int r, double d) {
        // 128, the coast, is near the brush's edge; the rest of the fade lets a rough coast wander.
        const auto v = static_cast<std::uint8_t>(std::clamp((1 - d) * 1280.0, 0.0, 255.0));
        std::uint8_t& at = map.land[cellAt(map, c, r)];
        at = sea ? std::min(at, static_cast<std::uint8_t>(255 - v)) : std::max(at, v);
    });
}

PaintRect fillLand(WorldPaint& map, const std::vector<std::pair<double, double>>& outline, bool sea) {
    if (outline.size() < 3) return {};
    int c0 = map.cols, c1 = -1, r0 = map.rows, r1 = -1;
    std::vector<double> cuts;
    for (int r = 0; r < map.rows; ++r) {
        const double y = (r + 0.5) * kPaintCell;
        cuts.clear();
        for (std::size_t i = 0; i < outline.size(); ++i) {
            const auto& a = outline[i];
            const auto& b = outline[(i + 1) % outline.size()];
            if ((a.second <= y) != (b.second <= y))
                cuts.push_back(a.first + (y - a.second) / (b.second - a.second) * (b.first - a.first));
        }
        std::sort(cuts.begin(), cuts.end());
        for (std::size_t i = 0; i + 1 < cuts.size(); i += 2) {
            const double from = std::clamp(cuts[i] / kPaintCell - 0.5, 0.0, static_cast<double>(map.cols));
            const double to = std::clamp(cuts[i + 1] / kPaintCell - 0.5, -1.0, static_cast<double>(map.cols - 1));
            for (int c = static_cast<int>(std::ceil(from)); c <= static_cast<int>(std::floor(to)); ++c) {
                map.land[cellAt(map, c, r)] = sea ? 0 : 255;
                c0 = std::min(c0, c);
                c1 = std::max(c1, c);
                r0 = std::min(r0, r);
                r1 = std::max(r1, r);
            }
        }
    }
    return redraw(map, c0, r0, c1, r1);
}

PaintRect paintGround(WorldPaint& map, double x, double y, Ground ground, const PaintBrush& brush) {
    const double soft = std::clamp(brush.softness, 0.0, 1.0);
    return eachCell(map, x, y, brush.radius, [&](int c, int r, double d) {
        double a = std::clamp(brush.strength, 0.0, 1.0);
        if (soft > 0 && d > 1 - soft) a *= 1 - (d - (1 - soft)) / soft;
        Ground lay = ground;
        if (brush.vary) {
            const auto cx = static_cast<float>(c), cy = static_cast<float>(r);
            const auto roll = [&](std::uint32_t salt) {
                return std::clamp((fbm(map.seed + salt, cx / 20, cy / 20) - 0.2f) / 0.6f, 0.0f, 1.0f);
            };
            lay = companion(ground, roll(101), roll(111));
        }
        const std::size_t i = cellAt(map, c, r);
        for (int g = 0; g < kGroundCount; ++g) { // grass is what's left, so it has no layer of its own
            auto& cover = map.covers[static_cast<std::size_t>(g)];
            if (g == 0) continue;
            if (static_cast<Ground>(g) == lay) {
                if (cover.empty()) cover.assign(map.land.size(), 0);
                cover[i] = static_cast<std::uint8_t>(std::min(255.0, std::ceil(cover[i] + (255 - cover[i]) * a)));
            } else if (!cover.empty()) {
                cover[i] = static_cast<std::uint8_t>(cover[i] * (1 - a));
            }
        }
    });
}

void PaintUndo::begin(const WorldPaint& map) { start_ = map; }

bool PaintUndo::end(const WorldPaint& map) {
    Stroke stroke;
    const std::vector<std::uint8_t> none(map.land.size(), 0);
    for (int layer = -1; layer < kGroundCount; ++layer) {
        const auto& was = layer < 0 ? start_.land : start_.covers[static_cast<std::size_t>(layer)];
        const auto& is = layer < 0 ? map.land : map.covers[static_cast<std::size_t>(layer)];
        if (was == is || start_.land.size() != map.land.size()) continue;
        const auto& before = was.empty() ? none : was;
        const auto& after = is.empty() ? none : is;
        for (int r = 0; r < map.rows; r += kBlock)
            for (int c = 0; c < map.cols; c += kBlock) {
                Block b{layer, c, r, {}, {}};
                const int w = std::min(kBlock, map.cols - c), h = std::min(kBlock, map.rows - r);
                for (int y = r; y < r + h; ++y) {
                    const auto from = static_cast<std::ptrdiff_t>(cellAt(map, c, y));
                    b.before.insert(b.before.end(), before.begin() + from, before.begin() + from + w);
                    b.after.insert(b.after.end(), after.begin() + from, after.begin() + from + w);
                }
                if (b.before != b.after) stroke.push_back(std::move(b));
            }
    }
    start_ = {};
    if (stroke.empty()) return false;
    for (const auto& s : undone_) bytes_ -= sizeOf(s);
    undone_.clear();
    bytes_ += sizeOf(stroke);
    done_.push_back(std::move(stroke));
    while (bytes_ > kMaxBytes && done_.size() > 1) {
        bytes_ -= sizeOf(done_.front());
        done_.erase(done_.begin());
    }
    return true;
}

std::size_t PaintUndo::sizeOf(const Stroke& stroke) {
    std::size_t n = 0;
    for (const auto& b : stroke) n += b.before.size() + b.after.size() + sizeof(Block);
    return n;
}

PaintRect PaintUndo::apply(WorldPaint& map, const Stroke& stroke, bool after) {
    PaintRect out;
    for (const auto& b : stroke) {
        auto& data = b.layer < 0 ? map.land : map.covers[static_cast<std::size_t>(b.layer)];
        if (data.empty()) data.assign(map.land.size(), 0);
        const auto& from = after ? b.after : b.before;
        const int w = std::min(kBlock, map.cols - b.col), h = std::min(kBlock, map.rows - b.row);
        for (int y = 0; y < h; ++y)
            std::copy_n(from.begin() + static_cast<std::ptrdiff_t>(y) * w, w,
                        data.begin() + static_cast<std::ptrdiff_t>(cellAt(map, b.col, b.row + y)));
        out = out.joined(redraw(map, b.col, b.row, b.col + w - 1, b.row + h - 1));
    }
    return out;
}

PaintRect PaintUndo::undo(WorldPaint& map) {
    if (done_.empty()) return {};
    const PaintRect out = apply(map, done_.back(), false);
    undone_.push_back(std::move(done_.back()));
    done_.pop_back();
    return out;
}

PaintRect PaintUndo::redo(WorldPaint& map) {
    if (undone_.empty()) return {};
    const PaintRect out = apply(map, undone_.back(), true);
    done_.push_back(std::move(undone_.back()));
    undone_.pop_back();
    return out;
}

std::vector<std::uint8_t> drawWorldPaint(const WorldPaint& map, PaintRect piece, int threads) {
    const int x0 = std::clamp(piece.x, 0, map.width), y0 = std::clamp(piece.y, 0, map.height);
    piece = {x0, y0, std::clamp(piece.x + piece.w, x0, map.width) - x0,
             std::clamp(piece.y + piece.h, y0, map.height) - y0};
    if (piece.empty()) return {};
    if (threads <= 0) threads = static_cast<int>(std::max(1u, std::thread::hardware_concurrency()));
    // Bands of whole cells, so each thread draws its own rows.
    const int bands = std::clamp(piece.h / 64, 1, threads);
    std::vector<std::uint8_t> out(static_cast<std::size_t>(piece.w) * static_cast<std::size_t>(piece.h) * 4);
    const auto band = [&](int i) {
        const int from = piece.h * i / bands, to = piece.h * (i + 1) / bands;
        const Canvas c = Piece(map, {piece.x, piece.y + from, piece.w, to - from}).draw();
        std::copy(c.px.begin(), c.px.end(),
                  out.begin() + static_cast<std::ptrdiff_t>(from) * static_cast<std::ptrdiff_t>(piece.w) * 4);
    };
    std::vector<std::thread> workers;
    for (int i = 1; i < bands; ++i) workers.emplace_back(band, i);
    band(0);
    for (auto& w : workers) w.join();
    return out;
}

} // namespace dnd
