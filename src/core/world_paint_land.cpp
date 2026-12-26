// The painted land terrains: the color of their ground, and what stands on it.
#include "core/world_paint_art.h"

namespace dnd::paint {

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

Spot spotAt(std::uint32_t seed, float x, float y, float amount) {
    return {seed, x, y, amount, fbm(seed + 11, x / 90, y / 90), noise(seed + 12, x / 3.1f, y / 3.1f) - 0.5f};
}

// The painted ground at a pixel.
Rgb paintedGround(Ground ground, std::uint32_t seed, float x, float y, float amount, float water) {
    Spot s = spotAt(seed, x, y, amount);
    s.water = water;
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
    default: return artOf(ground)->ground(s);
    }
}

// The parchment at a pixel, and what of a terrain is drawn as a texture instead of little pictures (0..1 ink).
Rgb parchment(std::uint32_t seed, float x, float y) {
    const float stain = fbm(seed + 41, x / 210, y / 210), grain = noise(seed + 42, x / 2.3f, y / 2.3f) - 0.5f;
    return lit(mix(rgb(0xdcc59a), rgb(0xf0dfb9), ramp(0.2f, 0.7f, stain)), 1 + grain * 0.045f);
}
Rgb inkTint(Ground ground) {
    if (const Art* art = artOf(ground)) return rgb(art->tint);
    static constexpr std::array<std::uint32_t, 17> kTints = {0xc9cf95, 0xa9b780, 0x93b07c, 0xe0c983, 0xdccb86, 0xa9ab83,
                                                             0xcfc48f, 0xbfb29a, 0xf0d79c, 0xdca67c, 0xcfcdb4, 0xf6f1e4,
                                                             0xd5e2e2, 0xa8948a, 0xc4b196, 0xa1b282, 0xa5b481};
    return rgb(kTints[static_cast<std::size_t>(ground)]);
}
float inkTexture(Ground ground, std::uint32_t seed, float x, float y) {
    if (const Art* art = artOf(ground)) return art->texture ? art->texture(seed, x, y) : 0;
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

void Piece::grassMark(Canvas& c, const Mark& k) const {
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

void Piece::dryShadow(Canvas& c, float x, float y, float w) const {
    if (m_.above) return topShadow(c, x, y, w, w * 0.45f, 0x3a2a18, 0.42f);
    oval(c, x + w * 0.5f, y + 0.2f, w * 1.2f, std::max(1.6f, w * 0.3f), 0x3a2a18, 0.42f, true);
}

void Piece::dryStone(Canvas& c, float x, float y, float w, float h, std::uint32_t rock, std::uint32_t salt) const {
    if (m_.above) return topStone(c, x, y, (w + h) * 0.5f, rock, salt, {});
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

void Piece::dryShrub(Canvas& c, float x, float y, float r, std::uint32_t twig, std::uint32_t h) const {
    if (m_.above) return bareCrown(c, x, y, r * 0.95f, shade(twig, 1.15), 0x3a2a18, h);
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

void Piece::dryGrass(Canvas& c, float x, float y, float r, std::uint32_t h) const {
    if (m_.above) return topTuft(c, x, y, r * 1.15f, 0x6a5a2a, 0xdcc87e, h);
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

void Piece::termiteMound(Canvas& c, float x, float y, float w, float h, std::uint32_t salt) const {
    if (m_.above) return topHeap(c, x, y, w, 0x9c7a55, salt, 0.35f);
    dryShadow(c, x, y, w);
    const float peak = (unitOf(salt >> 4) - 0.5f) * 0.5f;
    shaded(c, x - w - 1, y - h - 2, x + w + 1, y + 2, 0x9c7a55, [&](float px, float py) {
        const float s = (px - x) / w, up = y - py;
        const auto lobe = [&](float mid, float high, float wide) {
            return high * (1 - std::pow(std::min(1.0f, std::abs(s - mid) / wide), 1.6f));
        };
        const float high = std::max({lobe(peak, h, 0.55f), lobe(-0.45f, h * 0.55f, 0.5f), lobe(0.5f, h * 0.4f, 0.48f)});
        const float inside = std::min((high - up) * 0.6f, up + 0.8f + 0.8f * (1 - s * s));
        const float light =
            1.14f - 0.42f * ramp(-0.25f, 0.45f, s - peak * 0.5f) + (noise(salt, px / 1.6f, py / 3) - 0.5f) * 0.2f;
        return std::pair{std::clamp(inside + 0.5f, 0.0f, 1.0f),
                         kEdgeLight + (light - kEdgeLight) * ramp(0.2f, 1.3f, inside)};
    });
}

void Piece::savannaMark(Canvas& c, const Mark& k) const {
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

Piece::Plots Piece::plotsOf(std::uint32_t h) {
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

Piece::Vec Piece::fromPlan(float u, float v) const {
    const float x = u * kPlanCos - v * kPlanSin, y = u * kPlanSin + v * kPlanCos;
    return {x + (noise(m_.seed + 14, u / 330, v / 330) - 0.5f) * 64,
            y + (noise(m_.seed + 15, u / 330, v / 330) - 0.5f) * 64};
}

bool Piece::hasRoom(const Field& f) const {
    for (const auto [u, v] : {Vec{0.5f, 0.5f}, Vec{0.1f, 0.1f}, Vec{0.9f, 0.1f}, Vec{0.9f, 0.9f}, Vec{0.1f, 0.9f}}) {
        const Vec p = f.spot(u, v);
        if (coastAt(p.x, p.y) < 13) return false;
        Weights w, plain;
        weightsAt(p.x, p.y, w, plain);
        if (plain[static_cast<std::size_t>(Ground::Farmland)] + plain[0] < 0.78f) return false;
    }
    return true;
}

void Piece::drawField(Canvas& c, const Field& f) const {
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

void Piece::haystack(Canvas& c, float x, float y, std::uint32_t h) const {
    if (m_.above) return topHeap(c, x, y, 3.8f + 1.2f * rollOf(h, 1), 0xc2a252, h, 0.5f);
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

void Piece::barn(Canvas& c, float x, float y, std::uint32_t h) const {
    if (m_.above) { // its thatched roof, turned like the fields
        const float half = 7.5f + 1.5f * rollOf(h, 1), deep = 5.0f;
        const bool across = rollOf(h, 3) < 0.4f;
        const float cs = across ? -kPlanSin : kPlanCos, sn = across ? kPlanCos : kPlanSin;
        oval(c, x + 3, y + 3.4f, half * 1.05f, half * 0.9f, 0x1c2410, 0.55f, true);
        const float side = -sn * 0.62f + cs * 0.70f; // which way its slopes look
        shaded(c, x - half - 5, y - half - 5, x + half + 5, y + half + 5, rollOf(h, 2) < 0.6f ? 0x9a7443 : 0x8a5a40,
               [&](float px, float py) {
                   const float u = (px - x) * cs + (py - y) * sn, v = (py - y) * cs - (px - x) * sn;
                   const float in = std::min(half - std::abs(u), deep - std::abs(v)) + (noise(h, u, v) - 0.5f) * 0.6f;
                   float light =
                       1.0f - (v > 0 ? 0.26f : -0.26f) * side + (noise(h + 1, u / 1.2f, v / 4) - 0.5f) * 0.24f;
                   light -= 0.30f * std::clamp(1.0f - std::abs(v), 0.0f, 1.0f); // the ridge
                   return std::pair{std::clamp(in + 0.5f, 0.0f, 1.0f),
                                    kEdgeLight + (light - kEdgeLight) * ramp(0.2f, 1.2f, in)};
               });
        return;
    }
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

bool Piece::drawsFieldAt(const Mark& k, const Vec& mid) const {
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

void Piece::farmlandMark(Canvas& c, const Mark& k) const {
    if (lateness(k.h) > 0.6f) return; // one of nine is nearly always lower
    const float u = k.x * kPlanCos + k.y * kPlanSin, v = k.y * kPlanCos - k.x * kPlanSin;
    for (int row = floorOf((v - kNear) / kBlockHigh); row <= floorOf((v + kNear) / kBlockHigh); ++row) {
        const float shift = rollOf(hashOf(m_.seed + 17, 0, row), 1) * kBlockWide;
        for (int col = floorOf((u - shift - kNear) / kBlockWide); col <= floorOf((u - shift + kNear) / kBlockWide);
             ++col) {
            const float bx = static_cast<float>(col) * kBlockWide + shift, by = static_cast<float>(row) * kBlockHigh;
            const Plots plots = plotsOf(hashOf(m_.seed + 16, col, row));
            for (std::size_t n = 0; n < plots.count; ++n) {
                const Plot& p = plots.all[n];
                const Vec mid = fromPlan(bx + (p.x0 + p.x1) / 2, by + (p.y0 + p.y1) / 2);
                if (!drawsFieldAt(k, mid)) continue;
                // A lane is left around it, wider at some corners, so few fields are quite square.
                const auto lane = [&](int which) { return 1.0f + 6.5f * rollOf(p.h, which) * rollOf(p.h, which + 9); };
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

void Piece::plot(Canvas& c, const Field& f) const {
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

void Piece::reeds(Canvas& c, float x, float y, float s, std::uint32_t h) const {
    if (m_.above) {
        topTuft(c, x, y, (4.6f + 1.8f * rollOf(h, 3)) * s, 0x2b331a, 0x8b9350, h);
        for (int i = 0; rollOf(h, 6) >= 0.55f && i < 4; ++i) // cattails
            oval(c, x + (rollOf(h, 20 + i) - 0.5f) * 7 * s, y + (rollOf(h, 30 + i) - 0.5f) * 7 * s, 1.0f, 1.0f,
                 0x4a3522, 0.95f);
        return;
    }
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

std::pair<float, float> Piece::gnarled(Canvas& c, float x, float y, float high, float wide, bool bare,
                                       std::uint32_t h) const {
    if (m_.above) {
        bareCrown(c, x, y, high * 0.55f, 0x76755b, 0x1c2410, h);
        return {x, y};
    }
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

void Piece::swampTree(Canvas& c, float x, float y, const Mark& k) const {
    const float a = rollOf(k.h, 2), b = rollOf(k.h, 3), s = k.size;
    const bool bare = rollOf(k.h, 10) < 0.45f;
    const float high = (bare ? 18 + 8 * a : 16 + 6 * a) * s, r = (6.6f + 2.6f * b) * s;
    footShadow(c, x, y, bare ? 5 * s : r);
    const auto [tx, ty] = gnarled(c, x, y, high, (bare ? 2.4f + 0.8f * b : 2.0f + 0.5f * b) * s, bare, k.h);
    if (bare) return;
    const std::uint32_t leaf = leafOf(k, 0x52663a, 0x71803f, 0x8f8a52);
    if (m_.above) return crown(c, x, y, r * 1.35f, leaf, k.h);
    const float way = rollOf(k.h, 13) < 0.5f ? -1.0f : 1.0f;
    // A bough of leaves, wider than high, with moss hanging from its underside.
    const auto bough = [&](float cx, float cy, float rx, float light, int salt) {
        const int strands = 4 + static_cast<int>(rx * 0.55f);
        for (int pass = 0; pass < 2; ++pass)
            for (int i = 0; i < strands; ++i) {
                const float t = 2 * (static_cast<float>(i) + rollOf(k.h, salt + i)) / static_cast<float>(strands) - 1;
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

std::optional<Piece::Mark> Piece::pondNear(float x, float y) const {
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

void Piece::smallPond(Canvas& c, const Mark& k) const {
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

void Piece::swampMark(Canvas& c, const Mark& k) const {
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
                    const float px = x + (rollOf(k.h, 20 + i) - 0.5f) * 9, py = y + (rollOf(k.h, 24 + i) - 0.5f) * 5;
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
        if (std::abs(there + 0.8f) < 3 && poolStands(x, y, there) > 0.5f) reeds(c, x, y, s * (0.75f + 0.45f * b), k.h);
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

void Piece::dune(Canvas& c, float x, float y, float W, float H, std::uint32_t h) const {
    if (m_.above)
        return topDune(c, x, y, W * 0.85f, packed(mix(rgb(0xead29a), rgb(0xf0dcaa), rollOf(h, 25))), 0x8a6a3e, h);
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

void Piece::cactus(Canvas& c, float x, float y, float h, std::uint32_t salt) const {
    if (m_.above) { // ribbed columns, the arms beside the stem
        const float turn = rollOf(salt, 41) * 6.2831853f;
        topShadow(c, x, y, 2.6f, h * 0.35f, 0x3a2a18, 0.45f);
        for (int i = 2; i >= 0; --i) {
            if (i == 1 && rollOf(salt, 44) >= 0.75f) continue;
            const float r = i ? 1.9f : 2.9f, out = i ? 4.0f : 0.0f, way = turn + (i == 2 ? 3.4f : 0.0f);
            const float cx = x + std::cos(way) * out, cy = y + std::sin(way) * out;
            shaded(c, cx - r - 1, cy - r - 1, cx + r + 1, cy + r + 1, 0x7d8a52, [&](float px, float py) {
                const float dx = px - cx, dy = py - cy, d = std::sqrt(dx * dx + dy * dy), inside = r - d;
                const float rib = std::cos(std::atan2(dy, dx) * 7) * ramp(0.3f, 1.0f, d / r);
                const float light = 1.10f - 0.26f * (dx * 0.62f + dy * 0.7f) / r + 0.20f * rib;
                return std::pair{std::clamp(inside + 0.7f, 0.0f, 1.0f),
                                 kEdgeLight + (light - kEdgeLight) * ramp(-0.2f, 0.9f, inside)};
            });
        }
        return;
    }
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

void Piece::desertMark(Canvas& c, const Mark& k) const {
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

void Piece::tower(Canvas& c, float x, float y, float W, float H, std::uint32_t h) const {
    if (m_.above) return topStone(c, x, y, W * 1.15f, 0xb8805f, h, {0.62f, H * 0.4f, true, 0, 0x3a1e12});
    const float ry = W * 0.20f + 0.5f, scree = 0.26f + 0.14f * rollOf(h, 21), flare = std::min(W * 0.55f, 7.0f) + 1.5f;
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
        const float half = W * (1 + 0.07f * (1 - t)) + flare * std::pow(skirt, 1.5f) +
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

void Piece::spire(Canvas& c, float x, float y, float W, float H, std::uint32_t h) const {
    if (m_.above) return topStone(c, x, y, W * 1.45f, 0xb8805f, h, {0.35f, H * 0.45f, false, 0, 0x3a1e12});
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

void Piece::badlandsMark(Canvas& c, const Mark& k) const {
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
    } else if (kind < 0.54f * deep && m_.above) { // spires, in a loose bunch
        for (int i = 0; i < 3; ++i) {
            if (i && rollOf(k.h, 40 + i) < 0.3f) continue;
            const float turn = 6.2831853f * (rollOf(k.h, 44) + 0.3f * static_cast<float>(i)),
                        out = i ? 8.0f * grown : 0.0f;
            spire(c, x + std::cos(turn) * out, y + std::sin(turn) * out, (2.0f + 1.8f * rollOf(k.h, 47 + i)) * grown,
                  14 * grown, k.h + static_cast<std::uint32_t>(i));
        }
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

bool Piece::lies(Ground ground, float x, float y) const {
    Weights w;
    Weights plain;
    weightsAt(x, y, w, plain);
    return w[static_cast<std::size_t>(ground)] > 0.9f;
}

void Piece::boulder(Canvas& c, float x, float y, float r, std::uint32_t rock, std::uint32_t h, float snow,
                    std::uint32_t shadow) const {
    if (m_.above) return topStone(c, x, y, r * 1.1f, rock, h, {0.35f, 0, false, snow, shadow});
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

void Piece::coldConifer(Canvas& c, const Mark& k, float w, float h, float bend, bool snow) const {
    if (m_.above)
        return coniferCrown(c, k.x, k.y, w * 1.25f, leafOf(k, 0x44604a, 0x5b7050, 0x6c7a58), k.h, snow ? 0.75f : 0.0f);
    const float x = k.x, y = k.y, tiers = std::clamp(h / 4.6f, 2.5f, 5.0f);
    oval(c, x + w * 0.55f, y + 0.4f, w * 1.25f, std::max(1.8f, w * 0.38f), snow ? kColdShadow : 0x262c20, 0.45f, true);
    trunk(c, x, y, 4, 1.5f);
    const float foot = y - 2, top = foot - h, lop = (rollOf(k.h, 9) - 0.5f) * 0.35f;
    const std::uint32_t leaf = leafOf(k, 0x44604a, 0x5b7050, 0x6c7a58);
    for (int pass = 0; pass < (snow ? 2 : 1); ++pass)
        shaded(c, x - w * 1.5f - 2, top - 1, x + w * 1.5f + 2 + std::abs(bend), foot + 3, pass == 0 ? leaf : 0xf1f5f8u,
               [&](float px, float py) {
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
                       cover *= ramp(0.10f, 0.26f, tier) * ramp(0.86f, 0.68f, tier + needles * 0.35f + 0.10f * dark);
                       light = 1.02f - 0.20f * dark;
                   }
                   return std::pair{cover, kEdgeLight + (light - kEdgeLight) * ramp(0.4f, 1.4f, in)};
               });
}

void Piece::shrub(Canvas& c, float x, float y, float w, std::uint32_t leaf, std::uint32_t h) const {
    if (m_.above) {
        crown(c, x + w * 1.1f, y + w * 0.5f, w * 0.6f, shade(leaf, 0.95), h + 1);
        return crown(c, x, y, w * 0.9f, leaf, h);
    }
    oval(c, x + w * 0.9f, y + 0.4f, w * 1.6f, 2.2f, 0x262c20, 0.45f, true);
    foliage(c, x + w * 1.45f, y - w * 0.26f, w * 0.55f, w * 0.34f, shade(leaf, 0.92), h + 2, 0.4f);
    foliage(c, x + w * 0.75f, y - w * 0.45f, w * 0.75f, w * 0.52f, shade(leaf, 0.97), h + 1, 0.35f);
    foliage(c, x, y - w * 0.62f, w * 0.8f, w * 0.72f, shade(leaf, 1.05), h, 0.35f);
}

void Piece::tundraMark(Canvas& c, const Mark& k) const {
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

void Piece::snowDrift(Canvas& c, const Mark& k) const {
    if (m_.above) return topDune(c, k.x, k.y, 12 + 16 * rollOf(k.h, 2) * rollOf(k.h, 2), 0xfbfdff, 0x7d9dba, k.h);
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

void Piece::snowMark(Canvas& c, const Mark& k) const {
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

void Piece::iceBlock(Canvas& c, float x, float y, float w, float h, std::uint32_t id) const {
    if (m_.above) return topStone(c, x, y, w * 1.3f, 0xb4d3e4, id, {0.45f, h * 0.3f, false, 0, kColdShadow});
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

void Piece::iceMark(Canvas& c, const Mark& k) const {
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

bool Piece::aloneIn(const Mark& k) const {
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

void Piece::lava(Canvas& c, const Mark& k, float x, float y, float foot, float way, float width, float length) const {
    if (m_.above)
        return topLava(c, k.x, k.y, rollOf(k.h, 12) * 6.2831853f, width * 1.4f, std::min(length, kMarkReach - 4.0f),
                       k.h);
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

void Piece::volcano(Canvas& c, const Mark& k, float W, float H, float mouth, bool hot) const {
    if (m_.above) return topVolcano(c, k.x, k.y, W * 1.1f, mouth * 1.45f, 0x786862, hot, k.h);
    const float x = k.x, y = k.y, top = y - H, bowl = std::max(1.3f, mouth * 0.36f);
    const float mid = x + (rollOf(k.h, 4) - 0.5f) * W * 0.3f;
    const float tip = (rollOf(k.h, 5) - 0.5f) * 0.3f; // the crater's rim is higher on one side
    const auto stands = [&](float px) {
        const float dx = px - mid, rim = std::abs(dx) / mouth;
        const float jag = (noise(k.h, px / 2.6f, 1) - 0.5f) * 2.6f;
        if (rim < 1) return H + bowl * std::sqrt(1 - rim * rim) + dx * tip + jag * 0.5f;
        const float reach = (dx < 0 ? mid - x + W : x + W - mid) - mouth;
        const float t = std::min(1.0f, (std::abs(dx) - mouth) / reach);
        return (H + (dx < 0 ? -mouth : mouth) * tip) * std::pow(1 - t, 1.45f) + jag * std::min(1.0f, 2.5f * (1 - t));
    };
    oval(c, x + W * 0.45f, y - 0.3f, W * 1.05f, W * 0.24f, 0x14100f, 0.5f, true);
    const float slant = (rollOf(k.h, 6) - 0.2f) * W * 0.4f, turns = 1.7f + 0.9f * rollOf(k.h, 7);
    const auto ridgeAt = [&](float py) {
        const float down = std::clamp((py - top) / H, 0.0f, 1.0f);
        return mid + mouth * 0.25f + slant * down + (noise(k.h + 2, py / 5, 2) - 0.5f) * 5 * std::min(1.0f, down * 3);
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

void Piece::smoke(Canvas& c, const Mark& k, float x, float y, float height) const {
    if (m_.above) return topSmoke(c, k.x, k.y, height * 1.4f, 2.4f, 0xa89f99, 0.5f, k.h);
    constexpr int kPuffs = 14;
    for (int i = 0; i < kPuffs; ++i) {
        const float t = static_cast<float>(i) / (kPuffs - 1), r = 1.5f + 2.6f * t;
        const float drift = t * t * height * 0.55f + (noise(k.h + 31, t * 3.2f, 6) - 0.5f) * 5 * t;
        oval(c, x + drift, y - t * height, r, r * 0.9f, 0xa89f99, 0.55f * (1 - t * 0.85f), true);
    }
}

void Piece::shard(Canvas& c, float x, float y, float w, float h, float lean, std::uint32_t rock,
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

void Piece::shards(Canvas& c, const Mark& k, float w, float h, std::uint32_t rock) const {
    if (m_.above) return topShards(c, k.x, k.y, w + h * 0.55f, rock, k.h);
    const float way = rollOf(k.h, 13) < 0.5f ? -1.0f : 1.0f, many = rollOf(k.h, 14), x = k.x, y = k.y;
    footShadow(c, x, y, w * 1.5f);
    if (many > 0.3f) shard(c, x + way * w * 1.15f, y - 0.8f, w * 0.75f, h * 0.68f, way * w * 0.5f, rock, k.h + 1);
    shard(c, x, y, w, h, (rollOf(k.h, 15) - 0.4f) * w, rock, k.h + 2);
    if (many > 0.65f)
        shard(c, x - way * w * 1.1f, y + 1.2f, w * 0.7f, h * 0.42f, -way * w * 0.3f, shade(rock, 1.05), k.h + 3);
}

void Piece::stump(Canvas& c, const Mark& k, float w, float h, std::uint32_t wood) const {
    if (m_.above) return topStump(c, k.x, k.y, w * 1.15f, wood, k.h);
    const float x = k.x, y = k.y, lean = (rollOf(k.h, 15) - 0.5f) * 0.4f, high = rollOf(k.h, 16);
    footShadow(c, x, y, w * 1.6f);
    shaded(c, x - w * 2 - h * 0.3f, y - h * 1.2f - 1, x + w * 2 + h * 0.3f, y + 2, wood, [&](float px, float py) {
        const float up = (y - py) / h, dx = px - x - lean * (y - py), s = dx / w;
        const float half = w * (1 + 0.55f * ramp(0.35f, -0.1f, up)); // it widens into its roots
        const float splinter =
            (1 - 0.22f * std::abs(s - (high - 0.5f) * 1.6f) - 0.4f * noise(k.h, px * 0.9f, 2) - up) * h;
        const float inside = std::min({half - std::abs(dx), splinter + 1, y + 1.2f - py});
        const float cover = std::clamp(inside + 0.5f, 0.0f, 1.0f);
        const float light = 1.12f - 0.30f * ramp(-0.4f, 0.8f, s) + (noise(k.h + 4, px / 0.9f, py / 5) - 0.5f) * 0.3f;
        return std::pair{cover, kEdgeLight + (light - kEdgeLight) * ramp(0.2f, 1.2f, inside)};
    });
}

void Piece::volcanicMark(Canvas& c, const Mark& k) const {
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

void Piece::deadTree(Canvas& c, const Mark& k) const {
    if (m_.above)
        return bareCrown(c, k.x, k.y, (8 + 5.5f * rollOf(k.h, 2)) * k.size,
                         packed(mix(rgb(0x7a6852), rgb(0x8f816c), rollOf(k.h, 6))), 0x2c2419, k.h);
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

void Piece::boulder(Canvas& c, float x, float y, float rx, float ry, std::uint32_t rock, std::uint32_t salt) const {
    if (m_.above) return topStone(c, x, y, (rx + ry) * 0.5f, rock, salt, {});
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

void Piece::ribs(Canvas& c, const Mark& k) const {
    if (m_.above) { // a spine, and ribs out to both sides of it
        const float turn = rollOf(k.h, 13) * 6.2831853f, cs = std::cos(turn), sn = std::sin(turn), s = k.size * 9;
        topShadow(c, k.x, k.y, s * 0.8f, 2, 0x2a2014, 0.4f);
        for (int pass = 0; pass < 2; ++pass) {
            const float more = pass == 0 ? 1.6f : 0.0f;
            const std::uint32_t color = pass == 0 ? 0x352b1f : 0xcbbfa2;
            const auto bone = [&](float u0, float v0, float u1, float v1, float wide) {
                line(c, k.x + (u0 * cs - v0 * sn) * s, k.y + (u0 * sn + v0 * cs) * s, k.x + (u1 * cs - v1 * sn) * s,
                     k.y + (u1 * sn + v1 * cs) * s, wide + more, color, 1);
            };
            bone(-1.1f, 0, 1.1f, 0, 1.5f);
            for (int i = 0; i < 6; ++i) {
                const float u = -0.8f + 0.3f * static_cast<float>(i),
                            len = 0.55f * std::sin(0.6f + 0.42f * static_cast<float>(i));
                for (const float side : {-1.0f, 1.0f}) {
                    if (rollOf(k.h, 20 + i * 2 + (side > 0)) < 0.18f) continue;
                    bone(u, 0, u - 0.05f, side * len * 0.6f, 1.2f);
                    bone(u - 0.05f, side * len * 0.6f, u - 0.18f, side * len, 0.9f);
                }
            }
        }
        return;
    }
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

void Piece::wastelandMark(Canvas& c, const Mark& k) const {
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
    } else if (m_.above) {
        topTuft(c, k.x, k.y, (2.4f + 1.4f * a) * s, 0x4a3f2c, 0x7a6a4a, k.h);
    } else { // dry stalks
        for (int i = -2; i <= 2; ++i) {
            const float at = static_cast<float>(i);
            line(c, k.x + at * 1.1f, k.y, k.x + at * 2.1f, k.y - (3 + 3 * rollOf(k.h, 60 + i)) * s, 1, 0x5f5138, 0.75f);
        }
    }
}

} // namespace dnd::paint
