// Muted grounds (#551): plain earth in quiet colors with nothing standing on it, for stamps to stand out on and for
// laying thinly over each other, and a gray-teal sea.
#include "core/world_paint_art.h"

namespace dnd::paint {

namespace {

struct Muted {
    std::uint32_t dark, light, stain; // the stain lies in loose patches
    float stained = 0.5f;             // how strongly
    float grain = 0.12f;
};

// Broad changes of light, patches with worn edges, and the tooth of rough paper.
Rgb muted(const Spot& s, const Muted& m, std::uint32_t salt) {
    Rgb c = s.base(m.dark, m.light, m.grain);
    const float wx = s.x + 22 * noise(s.seed + salt, s.x / 31, s.y / 31),
                wy = s.y + 22 * noise(s.seed + salt + 1, s.x / 31, s.y / 31);
    const float patch = fbm(s.seed + salt + 2, wx / 64, wy / 52);
    c = mix(c, rgb(m.stain), ramp(0.5f, 0.72f, patch) * m.stained);
    const float tooth = fbm(s.seed + salt + 5, s.x / 5, s.y / 5) - 0.5f;
    return lit(c, 1 + tooth * 0.16f);
}

// Short strokes of a dry brush, lying every way: how much darker a spot is.
float strokes(std::uint32_t seed, float x, float y, float apart) {
    const Cells at = cells(seed, x / apart, y / apart);
    const float turn = unitOf(at.id) * 3.14159f;
    const float line = noise(seed + 1, (x * std::cos(turn) + y * std::sin(turn)) / 1.7f,
                             (y * std::cos(turn) - x * std::sin(turn)) / 9);
    return ramp(0.62f, 0.9f, line) * ramp(0.02f, 0.2f, at.edge);
}

Rgb oliveGround(const Spot& s) {
    return lit(muted(s, {0x5d6233, 0x7b7b45, 0x8b8049, 0.45f, 0.14f}, 701),
               1 - 0.1f * strokes(s.seed + 708, s.x, s.y, 13));
}
Rgb mossGround(const Spot& s) {
    return lit(muted(s, {0x424f36, 0x5a6741, 0x36452f, 0.55f, 0.15f}, 711),
               1 - 0.12f * strokes(s.seed + 718, s.x, s.y, 10));
}
Rgb jungleGround(const Spot& s) {
    return lit(muted(s, {0x243527, 0x35482f, 0x1b2b22, 0.6f, 0.16f}, 721),
               1 - 0.16f * strokes(s.seed + 728, s.x, s.y, 15));
}
// Sand that the wind has combed: low soft ripples.
Rgb combed(const Spot& s, const Muted& m, std::uint32_t salt) {
    const float bend = 26 * fbm(s.seed + salt + 7, s.x / 90, s.y / 70);
    const float wave = noise(s.seed + salt + 9, s.x / 46, (s.y + bend) / 5.5f) - 0.5f;
    return lit(muted(s, m, salt), 1 + wave * 0.07f);
}
Rgb paleSandGround(const Spot& s) { return combed(s, {0xb99a6c, 0xd0b182, 0xa98a5e, 0.4f, 0.08f}, 731); }
Rgb copperGround(const Spot& s) { return combed(s, {0xb07232, 0xcc9248, 0x9e642e, 0.45f, 0.1f}, 741); }
Rgb ochreGround(const Spot& s) {
    return lit(muted(s, {0x73582f, 0x957643, 0x5f4a2c, 0.5f, 0.15f}, 751),
               1 - 0.1f * strokes(s.seed + 758, s.x, s.y, 17));
}
Rgb blackRockGround(const Spot& s) {
    Rgb c = muted(s, {0x2b3132, 0x424949, 0x23282a, 0.5f, 0.14f}, 761);
    const float wx = s.x + 8 * noise(s.seed + 768, s.x / 11, s.y / 11),
                wy = s.y + 8 * noise(s.seed + 769, s.x / 11, s.y / 11);
    const Cells slab = cells(s.seed + 770, wx / 34, wy / 27);
    const float worn = ramp(0.35f, 0.65f, fbm(s.seed + 771, s.x / 40, s.y / 40)); // the cracks come and go
    c = lit(c, 0.94f + 0.12f * unitOf(slab.id));
    return lit(c, 1 - 0.42f * worn * (1 - ramp(0.0f, 0.07f, slab.edge)));
}
Rgb graySeaGround(const Spot& s) {
    const float swell = fbm(s.seed + 781, s.x / 150, s.y / 110), cloud = fbm(s.seed + 784, s.x / 46, s.y / 34);
    const Rgb c = mix(mix(rgb(0x45616a), rgb(0x58737a), ramp(0.25f, 0.75f, swell)), rgb(0x4a6b69),
                      0.5f * ramp(0.5f, 0.75f, cloud));
    return lit(c, 1 + (fbm(s.seed + 787, s.x / 8, s.y / 4) - 0.5f) * 0.12f + s.fine * 0.04f);
}

// On parchment: dots for sand, short dashes for grass and moss, cracks for rock.
template <int kSalt, int kShare> // of a hundred spots
float dots(std::uint32_t seed, float x, float y) {
    const Cells at = cells(seed + kSalt, x / 8, y / 8);
    return unitOf(at.id) * 100 < static_cast<float>(kShare) && at.edge > 0.5f ? 0.22f : 0;
}
template <int kSalt, int kShare>
float dashes(std::uint32_t seed, float x, float y) {
    constexpr float kWide = 15, kHigh = 9;
    const int row = floorOf(y / kHigh);
    const float along = x / kWide + (row & 1 ? 0.5f : 0.0f);
    const int col = floorOf(along);
    const std::uint32_t h = hashOf(seed + kSalt, col, row);
    if (unitOf(h) * 100 >= static_cast<float>(kShare)) return 0;
    const float u = (along - static_cast<float>(col) - 0.5f) * kWide + 4 * (unitOf(h >> 8) - 0.5f),
                v = y - (static_cast<float>(row) + 0.35f + 0.3f * unitOf(h >> 12)) * kHigh;
    return 0.42f * std::clamp(3.2f - std::abs(u), 0.0f, 1.0f) * std::clamp(1.05f - std::abs(v), 0.0f, 1.0f);
}
float rockCracks(std::uint32_t seed, float x, float y) {
    const float wx = x + 8 * noise(seed + 768, x / 11, y / 11), wy = y + 8 * noise(seed + 769, x / 11, y / 11);
    return 0.5f * (1 - ramp(0.015f, 0.06f, cells(seed + 770, wx / 34, wy / 27).edge));
}

Art plain(Rgb (*ground)(const Spot&), std::uint32_t tint, float (*texture)(std::uint32_t, float, float),
          float beach = 0.45f) {
    Art a;
    a.ground = ground;
    a.tint = tint;
    a.texture = texture;
    a.beach = beach;
    return a;
}

} // namespace

const Art kOliveGrass = plain(oliveGround, 0xb5b27a, dashes<801, 34>);
const Art kDarkMoss = plain(mossGround, 0x94a07c, dashes<802, 62>);
const Art kJungleFloor = plain(jungleGround, 0x75876c, dashes<803, 85>, 0);
const Art kPaleSand = plain(paleSandGround, 0xe3cc9c, dots<804, 16>);
const Art kCopperSand = plain(copperGround, 0xd79c66, dots<805, 30>);
const Art kDryOchre = plain(ochreGround, 0xc0a067, dashes<806, 16>);
const Art kBlackRock = plain(blackRockGround, 0x7f7d76, rockCracks, 0);
const Art kGraySea = [] {
    Art a = plain(graySeaGround, 0x93a8a3, dashes<807, 9>);
    a.border = seaBorder;
    return a;
}();

} // namespace dnd::paint
