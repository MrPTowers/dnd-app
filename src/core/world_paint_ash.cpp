// The volcanic lands (#263), in both looks: ash, cooled and molten lava, a burnt forest and sulfur springs. The
// volcanoes themselves are stamps.
#include "core/world_paint_art.h"

namespace dnd::paint {

namespace {

using Mark = Piece::Mark;
using Vec = Piece::Vec;

constexpr float kTurn = 6.2831853f;
constexpr std::uint32_t kAshShadow = 0x2e2b2a;

float roll(const Mark& k, int which) { return Piece::rollOf(k.h, which); }

// Fades slowly over whatever is next, as ash does.
float ashBorder(const Piece& p, float /*amount*/, float w, float /*x*/, float /*y*/) {
    return w + (0.5f - w) * 0.35f * static_cast<float>(std::clamp(p.m_.blend, 0.0, 1.0));
}

// Lies or doesn't lie: a clear, winding edge.
float crustBorder(const Piece& p, float amount, float w, float x, float y) {
    if (amount >= 0.99f) return std::max(w, 1.8f);
    const float bend = noise(p.m_.seed + 341, x / 13, y / 13) * 0.65f + noise(p.m_.seed + 342, x / 5, y / 5) * 0.35f;
    return w + 2.4f * (ramp(0.42f, 0.58f, amount + (bend - 0.5f) * 0.34f) - 0.5f);
}

// The same for molten lava, but surer: a narrow stream of it stays whole.
constexpr float kShore = 0.30f;                                         // the amount at its edge
float moltenShore(std::uint32_t seed, float amount, float x, float y) { // over 0 inside
    const float bend = noise(seed + 341, x / 13, y / 13) * 0.65f + noise(seed + 342, x / 5, y / 5) * 0.35f;
    return amount + (bend - 0.5f) * 0.16f - kShore;
}
float moltenBorder(const Piece& p, float amount, float w, float x, float y) {
    if (amount >= 0.99f) return std::max(w, 2.6f);
    return w + 4.4f * (ramp(-0.06f, 0.06f, moltenShore(p.m_.seed, amount, x, y)) - 0.5f);
}

// Whether this spot comes first of its terrain's spots nearer than `apart`, so big things don't overlap.
bool leads(const Piece& p, const Mark& k, const Art& art, float apart) {
    const bool ink = p.m_.look == PaintLook::Ink;
    const auto [gap, chance] = ink ? art.inkSpacing : art.spacing;
    const float loose = ink ? 0.6f : 1.0f, from = (1 - loose) / 2; // as in Piece::drawMarks
    const int reach = static_cast<int>(apart / gap) + 1, row = floorOf(k.y / gap);
    for (int j = row - reach; j <= row + reach; ++j) {
        const float shift = j & 1 ? 0.5f : 0.0f;
        const int col = floorOf(k.x / gap - shift);
        for (int i = col - reach; i <= col + reach; ++i) {
            const std::uint32_t h = hashOf(p.m_.seed + 200 + static_cast<std::uint32_t>(k.ground), i, j);
            if (h == k.h || unitOf(h * 2654435761u >> 8) >= chance || Piece::rollOf(h, 40) <= roll(k, 40)) continue;
            const float x = (static_cast<float>(i) + from + loose * unitOf(h) + shift) * gap;
            const float y = (static_cast<float>(j) + from + loose * unitOf(h >> 16)) * gap;
            if (std::hypot(x - k.x, y - k.y) < apart && p.amountAt(k.ground, x, y) > 0.62f) return false;
        }
    }
    return true;
}

// Short pen strokes around a spot on parchment.
struct Pen {
    const Piece& p;
    Canvas& c;
    float x, y;
    void operator()(float x0, float y0, float x1, float y1, float a = 0.85f, float wide = 1.2f) const {
        p.line(c, x + x0, y + y0, x + x1, y + y1, wide, kInk, a);
    }
    void arc(float cx, float cy, float rx, float ry, float from, float to, float a = 0.85f) const {
        constexpr int kParts = 14;
        for (int i = 0; i < kParts; ++i) {
            const float s = from + (to - from) * static_cast<float>(i) / kParts, t = s + (to - from) / kParts;
            (*this)(cx + rx * std::cos(s), cy + ry * std::sin(s), cx + rx * std::cos(t), cy + ry * std::sin(t), a);
        }
    }
};

// ---- Ashen

// Gray ash blown into long soft drifts, darker where it lies thin.
Rgb ashenGround(const Spot& s) {
    const float bend = noise(s.seed + 343, s.x / 60, s.y / 60) * 18;
    const float lie = relief(s.seed + 344, (s.x + s.y * 0.35f) / 62, (s.y + bend) / 24, 0.2f);
    const float thin = ramp(0.52f, 0.70f, fbm(s.seed + 345, s.x / 52, s.y / 36));
    Rgb out = mix(s.base(0x85827e, 0x9d9a96, 0.05f), rgb(0x67635f), thin * 0.75f);
    out = mix(rgb(0x7d766a), out, ramp(0.3f, 0.75f, s.amount));
    return lit(out, 1 + lie * 0.55f + s.fine * 0.04f);
}

// A dark stone, half buried: ash has blown up against it.
void buriedRock(const Piece& p, Canvas& c, float x, float y, float r, std::uint32_t h) {
    const std::uint32_t rock = shade(0x4c4846, 0.92 + 0.2 * Piece::rollOf(h, 6));
    p.boulder(c, x, y, r, rock, h, 0, kAshShadow);
    if (p.m_.above)
        p.oval(c, x - r * 0.75f, y - r * 0.55f, r * 0.75f, r * 0.62f, 0x9f9c98, 0.85f, true);
    else
        p.oval(c, x - r * 0.35f, y + 0.6f, r * 1.25f, r * 0.34f, 0x9b9894, 0.95f, true);
}

void ashenMark(const Piece& p, Canvas& c, const Mark& k) {
    const float kind = roll(k, 1), a = roll(k, 2), b = roll(k, 3), x = k.x, y = k.y, s = k.size;
    const bool alone = p.aloneIn(k);
    if (s < 0.8f && !alone) return;
    if (kind < 0.34f && s > 0.93f && !alone) {
        if (p.m_.above)
            p.topDune(c, x, y, 13 + 13 * a * a, 0xb9b6b2, 0x4d4946, k.h);
        else
            p.drift(c, k, {0xb4b1ad, 0x837f7b, 0x4c4846, 0x5b5754});
        return;
    }
    // The rocks lie together in some stretches.
    if (!alone && fbm(p.m_.seed + 346, x / 48, y / 48) + 0.3f * (roll(k, 7) - 0.5f) < 0.50f) return;
    const float r = (2.8f + 4.2f * a * a) * s;
    if (b > 0.35f) buriedRock(p, c, x + r * 1.6f, y - r * 0.4f, r * 0.55f, k.h + 1);
    if (kind > 0.80f && !p.m_.above) // from above, splinters look like stars
        p.shards(c, k, (2.8f + 1.8f * a) * s, (6 + 6 * b) * s, 0x4f4a48);
    else
        buriedRock(p, c, x, y, r, k.h);
    if (b > 0.7f) buriedRock(p, c, x - r * 1.5f, y + r * 0.7f, r * 0.4f, k.h + 2);
}

void ashenInk(const Piece& p, Canvas& c, const Mark& k) {
    const Pen pen{p, c, k.x, k.y};
    const float u = roll(k, 1), a = roll(k, 2), s = k.size;
    if (u < 0.42f && !p.aloneIn(k)) { // a drift: a long low line with a shorter one under it
        const float r = (9 + 6 * a) * s;
        pen.arc(0, 4, r, 5.5f, kTurn * 0.54f, kTurn * 0.93f, 0.7f);
        pen.arc(r * 0.35f, 8, r * 0.6f, 4, kTurn * 0.56f, kTurn * 0.90f, 0.45f);
    } else if (u < 0.74f) { // dark rocks
        const float r = (2.6f + 2 * a) * s;
        p.inkStone(c, k.x, k.y, r * 1.25f, 0, 0x8f8478, k.h);
        if (a > 0.4f) p.inkStone(c, k.x + r * 2.1f, k.y + r * 0.7f, r * 0.75f, 0, 0x8f8478, k.h + 1);
    } else { // specks of ash
        for (int i = 0; i < 5; ++i)
            p.oval(c, k.x + 22 * (roll(k, 20 + i) - 0.5f), k.y + 18 * (roll(k, 30 + i) - 0.5f), 0.85f, 0.85f, kInk,
                   0.5f);
    }
}

// ---- Lava field

// How the crust is broken: the distance to the nearest crack, in pixels, and which plate it is.
Cells plateAt(std::uint32_t seed, float x, float y) {
    const float wx = x + 12 * (noise(seed + 351, x / 17, y / 17) - 0.5f) + 5 * (noise(seed + 352, x / 5, y / 5) - 0.5f);
    const float wy = y + 12 * (noise(seed + 353, x / 17, y / 17) - 0.5f) + 5 * (noise(seed + 354, x / 5, y / 5) - 0.5f);
    Cells out = cells(seed + 355, wx / 29, wy / 25);
    out.edge *= 26;
    return out;
}

// Black plates of cooled lava, each with its own folds, and a dull glow in some of the cracks.
Rgb lavaFieldGround(const Spot& s) {
    const Cells plate = plateAt(s.seed, s.x, s.y);
    const float tone = unitOf(plate.id >> 4), turn = unitOf(plate.id >> 9) * kTurn;
    Rgb rock = lit(mix(rgb(0x3a3433), rgb(0x534a46), tone), 1 + s.fine * 0.16f);
    // Ropes: folds pushed up side by side while it still moved.
    const float bow = 5 * noise(s.seed + 356, s.x / 11, s.y / 11);
    const float fold = std::sin((s.x * std::cos(turn) + s.y * std::sin(turn)) / 1.9f + bow);
    rock = lit(rock, 1 + 0.085f * fold * ramp(2.0f, 6.0f, plate.edge) +
                         relief(s.seed + 357, s.x / 20, s.y / 20, 0.3f) * 0.8f);
    rock = lit(rock, 1 + 0.30f * ramp(3.4f, 1.6f, plate.edge)); // a raised rim
    const float wide = 0.7f + 1.5f * noise(s.seed + 358, s.x / 14, s.y / 14);
    const float hot = ramp(0.46f, 0.64f, fbm(s.seed + 359, s.x / 58, s.y / 58)) * ramp(0.7f, 0.95f, s.amount);
    const Rgb crack = mix(rgb(0x1a1514), mix(rgb(0x9a3a1a), rgb(0xd0702e), ramp(wide * 0.8f, 0, plate.edge)), hot);
    rock = mix(rock, rgb(0x8a3a1e), 0.42f * hot * ramp(7.0f, 0.5f, plate.edge)); // its light on the plates' rims
    return mix(rock, crack, ramp(wide + 0.5f, wide - 0.5f, plate.edge));
}

void lavaFieldMark(const Piece& p, Canvas& c, const Mark& k) {
    const float a = roll(k, 2), b = roll(k, 3), s = k.size;
    if (s < 0.9f) return;
    if (roll(k, 1) < 0.5f && !p.m_.above)
        p.shards(c, k, (3.0f + 2.2f * a) * s, (6 + 7 * b) * s, 0x5b514d);
    else {
        const float r = (3 + 3.5f * a) * s;
        p.boulder(c, k.x, k.y, r, 0x564d4a, k.h, 0, 0x14100f);
        if (b > 0.4f) p.boulder(c, k.x + r * 1.5f, k.y + 1.5f, r * 0.55f, 0x4e4643, k.h + 1, 0, 0x14100f);
    }
}

float lavaFieldTexture(std::uint32_t seed, float x, float y) {
    const Cells plate = plateAt(seed, x, y);
    const float wide = 0.4f + 0.9f * noise(seed + 358, x / 14, y / 14);
    return 0.85f * ramp(wide + 0.6f, wide - 0.4f, plate.edge);
}

void lavaFieldInk(const Piece& p, Canvas& c, const Mark& k) { // folds, side by side on one plate
    const float turn = unitOf(plateAt(p.m_.seed, k.x, k.y).id >> 9) * kTurn, cs = std::cos(turn), sn = std::sin(turn);
    for (int i = 0; i < 3; ++i) {
        const float off = 3.4f * (static_cast<float>(i) - 1),
                    len = 5.5f - 1.6f * static_cast<float>(i) + 2 * roll(k, 2);
        Vec last{};
        for (int j = 0; j <= 6; ++j) {
            const float u = len * (static_cast<float>(j) / 3 - 1),
                        v = off + 1.1f * std::sin(u * 0.55f + kTurn * roll(k, 3));
            const Vec at{k.x + u * cs - v * sn, k.y + u * sn + v * cs};
            if (j && plateAt(p.m_.seed, at.x, at.y).edge > 2.5f)
                p.line(c, last.x, last.y, at.x, at.y, 1.1f, kInk, 0.5f);
            last = at;
        }
    }
}

// ---- Molten lava

struct Melt {
    float crust; // over 0 on a raft of crust, in pixels or so
    float flow;  // 0..1, brighter where it runs
};
Melt meltAt(std::uint32_t seed, float x, float y) {
    const float wx = x + 20 * (noise(seed + 361, x / 38, y / 38) - 0.5f),
                wy = y + 20 * (noise(seed + 362, x / 38, y / 38) - 0.5f);
    const float raft = fbm(seed + 363, wx / 27, wy / 17), bits = noise(seed + 364, wx / 7, wy / 5);
    const float band = std::sin(wy / 6.5f + 5 * noise(seed + 365, wx / 30, wy / 15) + wx / 40);
    return {(raft + 0.16f * (bits - 0.5f) - 0.555f) * 46, 0.5f + 0.5f * band};
}

// Slow lava, deep orange, with rafts of dark crust on it and a black rim along its shore.
Rgb moltenGround(const Spot& s) {
    Melt melt = meltAt(s.seed, s.x, s.y);
    melt.crust -= 7 * ramp(0.95f, 0.6f, s.amount); // few rafts on a stream
    Rgb lava = mix(rgb(0x9c3518), rgb(0xc9632a), ramp(0.1f, 0.95f, melt.flow) * 0.75f + 0.25f * s.broad);
    lava = mix(lava, rgb(0xdd8d44), 0.55f * ramp(0.86f, 0.99f, melt.flow) * ramp(-1.5f, -5.0f, melt.crust));
    lava = mix(lava, rgb(0x6e2414), 0.75f * ramp(-3.2f, -0.2f, melt.crust)); // cooler beside the crust
    const float inside = moltenShore(s.seed, s.amount, s.x, s.y), shore = ramp(0.09f, 0.04f, inside);
    lava = mix(lava, rgb(0x6e2414), 0.6f * ramp(0.20f, 0.09f, inside));
    const float grain = noise(s.seed + 367, s.x / 2.2f, s.y / 2.2f) - 0.5f;
    const Rgb crust = lit(mix(rgb(0x372c29), rgb(0x4d403b), ramp(0, 5, melt.crust)), 1 + 0.22f * grain);
    return lit(mix(lava, crust, std::max(shore, ramp(-0.4f, 0.4f, melt.crust))), 1 + s.fine * 0.05f);
}

float moltenTexture(std::uint32_t seed, float x, float y) { // the rafts' outlines, and lines along the flow
    const Melt melt = meltAt(seed, x, y);
    const float edge = 0.85f * ramp(1.1f, 0.3f, std::abs(melt.crust));
    if (melt.crust > 0) return std::max(edge, 0.34f);
    const float gone = ramp(0.45f, 0.62f, noise(seed + 368, x / 16, y / 12));
    return std::max(edge, 0.55f * gone * ramp(0.93f, 0.985f, melt.flow) * ramp(-1.5f, -4.0f, melt.crust));
}

// ---- Burnt forest

Rgb burntForestGround(const Spot& s) {
    const float soot = ramp(0.40f, 0.68f, fbm(s.seed + 371, s.x / 30, s.y / 24));
    Rgb out = mix(s.base(0x7d7873, 0x918c86, 0.10f), rgb(0x4d4844), soot * 0.8f);
    out = mix(rgb(0x6f6950), out, ramp(0.25f, 0.75f, s.amount));
    return lit(out, 1 + relief(s.seed + 372, s.x / 24, s.y / 24, 0.25f) * 0.5f);
}

// A trunk lying on the ground, burnt black, with the stubs of its boughs.
void fallenTrunk(const Piece& p, Canvas& c, const Mark& k, float len) {
    const float turn = p.m_.above ? kTurn * roll(k, 21) : (roll(k, 21) - 0.5f) * 0.9f, cs = std::cos(turn),
                sn = std::sin(turn);
    const float flat = p.m_.above ? 1.0f : 0.6f;
    const auto bough = [&](float u0, float v0, float u1, float v1, float wide, std::uint32_t color, float off,
                           float a) {
        p.line(c, k.x + u0 * cs - v0 * sn + off, k.y + (u0 * sn + v0 * cs) * flat + off, k.x + u1 * cs - v1 * sn + off,
               k.y + (u1 * sn + v1 * cs) * flat + off, wide, color, a);
    };
    bough(-len, 0, len, 0, 3.4f, kAshShadow, 1.6f, 0.4f);
    for (const bool edge : {true, false}) {
        const float more = edge ? 1.3f : 0.0f;
        const std::uint32_t wood = edge ? 0x171412 : 0x4a433e;
        bough(-len, 0, len, 0, 2.4f + more, wood, 0, 1);
        for (int i = 0; i < 3; ++i) {
            const float u = len * (-0.3f + 0.45f * static_cast<float>(i)), way = (i & 1) == 0 ? 1.0f : -1.0f;
            bough(u, 0, u + 2.4f, way * (2.6f + 2.2f * roll(k, 24 + i)), 1.0f + more, wood, 0, 1);
        }
    }
    bough(-len * 0.9f, -0.5f, len * 0.8f, -0.5f, 0.7f, 0x7a716a, 0, 0.8f);
}

// What's left standing: a bare black trunk, a little crooked, broken off at the top or running out into thin boughs.
void burntTree(const Piece& p, Canvas& c, const Mark& k, float high, float thick) {
    const float x = k.x, y = k.y;
    const int boughs = roll(k, 14) < 0.35f ? 1 : 3 + static_cast<int>(1.9f * roll(k, 16));
    if (p.m_.above) { // from over its top: thin boughs out to some sides, and the long shadow it throws
        const float sx = high * 0.52f, sy = high * 0.58f, from = kTurn * roll(k, 17);
        p.line(c, x, y, x + sx * 0.6f, y + sy * 0.6f, thick * 0.9f, kAshShadow, 0.38f);
        p.line(c, x + sx * 0.6f, y + sy * 0.6f, x + sx, y + sy, thick * 0.5f, kAshShadow, 0.30f);
        for (int pass = 0; pass < 2; ++pass)
            for (int i = 0; i < boughs; ++i) {
                const float turn =
                    from + kTurn * (static_cast<float>(i) + 0.8f * roll(k, 30 + i)) / static_cast<float>(boughs);
                const float len = high * (0.20f + 0.20f * roll(k, 36 + i)),
                            bend = turn + 1.1f * (roll(k, 42 + i) - 0.5f);
                const float mx = x + std::cos(turn) * len * 0.55f, my = y + std::sin(turn) * len * 0.55f;
                const std::uint32_t wood = pass == 0 ? 0x171412 : 0x5b524c;
                const float more = pass == 0 ? 1.1f : 0.0f;
                p.line(c, x, y, mx, my, 1.4f + more, wood, 1);
                p.line(c, mx, my, x + std::cos(bend) * len, y + std::sin(bend) * len, 0.7f + more * 0.8f, wood, 1);
            }
        p.oval(c, x, y, thick * 0.42f + 0.9f, thick * 0.42f + 0.9f, 0x141110, 1);
        p.oval(c, x - 0.3f, y - 0.3f, thick * 0.36f, thick * 0.36f, 0x675d56, 1);
        return;
    }
    const float lean = (roll(k, 15) - 0.5f) * 0.36f * high, wave = 2.2f * (roll(k, 18) - 0.5f);
    const auto stem = [&](float t) { return Vec{x + lean * t + wave * std::sin(t * 4.2f), y - high * t}; };
    p.footShadow(c, x, y, thick * 1.8f);
    for (int pass = 0; pass < 3; ++pass) { // the dark edge, the wood, the light on its left
        const float more = pass == 0 ? 1.3f : 0.0f;
        const std::uint32_t wood = pass == 0 ? 0x141110 : pass == 1 ? 0x3d3632 : 0x857a72;
        constexpr int kParts = 7;
        for (int i = 0; i < kParts; ++i) {
            const float t = static_cast<float>(i) / kParts, wide = thick * (1.15f - 0.95f * std::sqrt(t));
            const float off = pass == 2 ? -wide * 0.26f : 0.0f;
            const Vec a = stem(t), b = stem(t + 1.0f / kParts);
            p.line(c, a.x + off, a.y, b.x + off, b.y, (pass == 2 ? wide * 0.34f : wide) + more, wood,
                   pass == 2 ? 0.8f : 1.0f);
        }
        if (pass == 2) break;
        for (int i = 0; i < boughs; ++i) { // boughs reach up and out, one longer than the next
            const float t =
                0.42f + 0.46f * (static_cast<float>(i) + 0.7f * roll(k, 30 + i)) / static_cast<float>(boughs);
            const float way = (roll(k, 19) < 0.5f) == ((i & 1) == 0) ? 1.0f : -1.0f;
            const float len = high * (0.16f + 0.26f * roll(k, 36 + i)) * (1.25f - 0.75f * t),
                        rise = 0.35f + 0.6f * roll(k, 42 + i);
            const Vec a = stem(t), m{a.x + way * len * 0.55f, a.y - len * 0.35f * rise};
            p.line(c, a.x, a.y, m.x, m.y, 1.25f + more, wood, 1);
            p.line(c, m.x, m.y, m.x + way * len * 0.30f, m.y - len * rise, 0.7f + more * 0.8f, wood, 1);
        }
    }
}

void burntForestMark(const Piece& p, Canvas& c, const Mark& k) {
    const float kind = roll(k, 1), a = roll(k, 2), b = roll(k, 3), s = k.size;
    if (kind < 0.11f && s > 0.85f)
        fallenTrunk(p, c, k, (8 + 5 * a) * s);
    else if (kind < 0.30f)
        p.stump(c, k, (1.8f + 0.9f * a) * s, (4 + 4 * b) * s, 0x4a423d);
    else if (kind < 0.36f)
        buriedRock(p, c, k.x, k.y, (2.6f + 1.8f * a) * s, k.h);
    else
        burntTree(p, c, k, (21 + 14 * a) * s, (3.2f + 1.3f * b) * s);
}

void burntForestInk(const Piece& p, Canvas& c, const Mark& k) {
    const float kind = roll(k, 1), a = roll(k, 2), s = k.size;
    const Pen pen{p, c, k.x, k.y};
    if (kind < 0.18f) { // a fallen one
        const float turn = p.m_.above ? kTurn * roll(k, 21) : (roll(k, 21) - 0.5f) * 0.8f, len = (7 + 3 * a) * s;
        const float cs = std::cos(turn) * len, sn = std::sin(turn) * len;
        pen(-cs, -sn, cs, sn, 0.9f, 2.6f);
        pen(0, 0, cs * 0.2f - sn * 0.4f, sn * 0.2f + cs * 0.4f);
        pen(-cs * 0.4f, -sn * 0.4f, -cs * 0.3f + sn * 0.35f, -sn * 0.3f - cs * 0.35f);
    } else if (p.m_.above) {
        const int boughs = kind < 0.32f ? 0 : 2 + static_cast<int>(2.9f * roll(k, 16));
        for (int i = 0; i < boughs; ++i) {
            const float turn =
                kTurn * (roll(k, 17) + (static_cast<float>(i) + 0.8f * roll(k, 30 + i)) / static_cast<float>(boughs));
            const float len = (5 + 4.5f * roll(k, 36 + i)) * s, bend = turn + 1.1f * (roll(k, 42 + i) - 0.5f);
            const float mx = std::cos(turn) * len * 0.55f, my = std::sin(turn) * len * 0.55f;
            pen(0, 0, mx, my, 0.9f, 1.7f);
            pen(mx, my, std::cos(bend) * len, std::sin(bend) * len, 0.85f, 1.0f);
        }
        p.oval(c, k.x, k.y, 2.3f, 2.3f, kInk, 0.95f);
        p.oval(c, k.x, k.y, 1.1f, 1.1f, 0xc9bca6, 1);
    } else {
        const float high = (kind < 0.32f ? 4.5f : 15 + 8 * a) * s, lean = (roll(k, 15) - 0.5f) * 6;
        pen(0, 6, lean * 0.5f + 0.8f, 6 - high * 0.5f, 0.95f, 2.8f);
        pen(lean * 0.5f + 0.8f, 6 - high * 0.5f, lean, 6 - high, 0.95f, 1.6f);
        pen(-3.5f, 6.4f, 4.5f, 6.4f, 0.55f);
        if (kind < 0.32f) return;
        for (int i = 0; i < 3; ++i) {
            const float t = 0.45f + 0.2f * (static_cast<float>(i) + 0.6f * roll(k, 30 + i)) / 1.5f,
                        len = 3 + 4 * roll(k, 36 + i);
            const float way = (roll(k, 19) < 0.5f) == ((i & 1) == 0) ? 1.0f : -1.0f, bx = lean * t, by = 6 - high * t;
            pen(bx, by, bx + way * len * 0.7f, by - len * 0.4f, 0.9f);
            pen(bx + way * len * 0.7f, by - len * 0.4f, bx + way * len, by - len * 1.1f, 0.85f, 1.0f);
        }
    }
}

// ---- Sulfur springs

// Crusts of sulfur and minerals: pale yellow, with rust and white where water has run.
Rgb sulfurGround(const Spot& s) {
    const float run = fbm(s.seed + 381, s.x / 40, s.y / 26), spot = fbm(s.seed + 382, s.x / 17, s.y / 13);
    Rgb out = s.base(0xcdb978, 0xdfd09a, 0.06f);
    out = mix(out, rgb(0xefe7cc), ramp(0.52f, 0.68f, run) * 0.8f);
    out = mix(out, rgb(0xb9874c), ramp(0.58f, 0.74f, spot) * ramp(0.55f, 0.42f, run) * 0.75f);
    out = mix(rgb(0x9b8f60), out, ramp(0.25f, 0.7f, s.amount));
    const float terrace = run * 8 - std::floor(run * 8); // low steps the water left
    return lit(out, 1 - 0.05f * ramp(0.16f, 0.02f, std::abs(terrace - 0.5f)) +
                        relief(s.seed + 383, s.x / 22, s.y / 22, 0.3f) * 0.35f);
}

// How far inside a pool of radius `r` a place is, 1 in its middle and 0 at its shore.
float poolIn(const Mark& k, float r, float flat, float px, float py) {
    const float dx = (px - k.x) / r, dy = (py - k.y) / (r * flat), d = std::sqrt(dx * dx + dy * dy) + 0.001f;
    const float edge = 0.80f + 0.42f * noise(k.h, 9 + dx / d * 1.6f, 9 + dy / d * 1.6f);
    return 1 - d / edge;
}

void hotPool(const Piece& p, Canvas& c, const Mark& k, float r) {
    const float flat = p.m_.above ? 0.92f : 0.56f, far = r * 1.9f;
    colored(p, c, k.x - far, k.y - far * flat, k.x + far, k.y + far * flat, [&](float px, float py) {
        const float in = poolIn(k, r, flat, px, py) + 0.05f * (noise(k.h + 1, px / 3.5f, py / 2.6f) - 0.5f);
        const float cover = ramp(-0.50f, -0.34f, in);
        if (cover <= 0) return std::pair{0.0f, Rgb{}};
        // Rings, from the shore inward: rust, yellow, white, then the water, deeper to its middle.
        Rgb at = rgb(0xb0763f);
        at = mix(at, rgb(0xd7a548), ramp(-0.30f, -0.22f, in));
        at = mix(at, rgb(0xeadf9f), ramp(-0.13f, -0.06f, in));
        at = mix(at, rgb(0x4e7f7c), ramp(-0.02f, 0.02f, in));
        at = mix(at, rgb(0x7fc2b4), ramp(0.05f, 0.12f, in));
        at = mix(at, rgb(0x4aa3a3), ramp(0.26f, 0.42f, in));
        at = mix(at, rgb(0x2f7f8a), ramp(0.55f, 0.75f, in));
        return std::pair{cover * 0.96f, lit(at, 1 + 0.06f * (noise(k.h + 2, px / 2, py / 2) - 0.5f))};
    });
    p.line(c, k.x - r * 0.38f, k.y - r * 0.30f * flat, k.x - r * 0.08f, k.y - r * 0.42f * flat, 0.9f, 0xd8efe6, 0.75f);
}

// Steam from (x, y), rising or, from above, drifting off.
void paleSteam(const Piece& p, Canvas& c, const Mark& k, float x, float y, float high, float wide) {
    if (p.m_.above) return p.topSmoke(c, x, y, high * 1.1f, wide, 0xf6f4ec, 0.72f, k.h);
    constexpr int kPuffs = 13;
    for (int i = 0; i < kPuffs; ++i) {
        const float t = static_cast<float>(i) / (kPuffs - 1), r = wide * (0.7f + 0.9f * t);
        const float drift = t * t * high * 0.4f + (noise(k.h + 31, t * 3.2f, 6) - 0.5f) * wide * 3 * t;
        p.oval(c, x + drift, y - t * high, r, r * 0.9f, 0xf6f4ec, 0.80f * (1 - t * 0.85f), true);
    }
}

void sulfurSpringsMark(const Piece& p, Canvas& c, const Mark& k) {
    const float a = roll(k, 2), b = roll(k, 3), s = k.size;
    if (leads(p, k, kSulfurSprings, 40) && (s > 0.88f || p.aloneIn(k))) {
        const float r = (7.5f + 7.5f * a) * s;
        hotPool(p, c, k, r);
        paleSteam(p, c, k, k.x + r * 0.15f, k.y - (p.m_.above ? 0.0f : r * 0.1f), (17 + 7 * b) * s, 2.2f + r * 0.13f);
        return;
    }
    if (s < 0.85f || !leads(p, k, kSulfurSprings, 23)) return;
    if (roll(k, 1) < 0.45f) { // a heap of sulfur around a hole that steams
        const float w = (3.4f + 2.2f * a) * s;
        if (p.m_.above) {
            p.topHeap(c, k.x, k.y, w * 1.15f, 0xe0c44e, k.h, 0.2f);
        } else {
            p.oval(c, k.x + w * 0.5f, k.y + 0.3f, w * 1.3f, w * 0.36f, 0x5a4a24, 0.4f, true);
            p.shaded(c, k.x - w - 1, k.y - w, k.x + w + 1, k.y + 2, 0xe0c44e, [&](float px, float py) {
                const float u = std::abs(px - k.x) / w, up = k.y - py;
                const float in =
                    std::min(w * 0.72f * (1 - u * u) - up + noise(k.h, px / 2, 2) - 0.5f, up + 1.4f * (1 - u * u));
                const float light = 1.10f - 0.32f * ramp(-0.4f, 0.8f, (px - k.x) / w);
                return std::pair{std::clamp(in + 0.5f, 0.0f, 1.0f),
                                 Piece::kEdgeLight + (light - Piece::kEdgeLight) * ramp(0.1f, 1.2f, in)};
            });
        }
        const float top = p.m_.above ? k.y : k.y - w * 0.66f;
        p.oval(c, k.x, top, w * 0.3f, w * (p.m_.above ? 0.3f : 0.17f), 0x4a3820, 0.95f);
        paleSteam(p, c, k, k.x, top, 12 * s, 1.5f);
    } else {
        p.boulder(c, k.x, k.y, (2.6f + 2 * a) * s, 0xa39572, k.h, 0, 0x5a4a24);
        if (b > 0.5f) p.boulder(c, k.x + 6 * s, k.y + 1.5f, (1.6f + b) * s, 0xad9c70, k.h + 1, 0, 0x5a4a24);
    }
}

void sulfurSpringsInk(const Piece& p, Canvas& c, const Mark& k) {
    const Pen pen{p, c, k.x, k.y};
    const float a = roll(k, 2), s = k.size;
    if (leads(p, k, kSulfurSprings, 44) && s > 0.85f) { // rings around still water, and steam
        const float r = (6.5f + 5 * a) * s, flat = p.m_.above ? 0.92f : 0.52f;
        const auto ring = [&](float at, float alpha) {
            Vec last{};
            for (int i = 0; i <= 26; ++i) {
                const float turn = kTurn * static_cast<float>(i) / 26, cs = std::cos(turn), sn = std::sin(turn);
                const float far = at * r * (0.80f + 0.42f * noise(k.h, 9 + cs * 1.6f, 9 + sn * 1.6f));
                const Vec to{cs * far, sn * far * flat};
                if (i) pen(last.x, last.y, to.x, to.y, alpha);
                last = to;
            }
        };
        p.shape(c, k.x - r * 1.4f, k.y - r * 1.4f, k.x + r * 1.4f, k.y + r * 1.4f, 0xc3d2c0,
                [&](float px, float py) { return std::clamp(poolIn(k, r, flat, px, py) * r + 0.5f, 0.0f, 1.0f); });
        ring(1, 0.9f);
        ring(1.32f, 0.45f);
        ring(0.55f, 0.4f);
        for (const float off : {-2.6f, 2.6f}) { // two threads of steam
            Vec last{off, 0};
            for (int i = 1; i <= 9; ++i) {
                const float t = static_cast<float>(i) / 9;
                const Vec to{off + 1.7f * std::sin(t * 7) + (p.m_.above ? 9 * t : 1.5f * t),
                             -(p.m_.above ? 7 : 12) * t * s};
                pen(last.x, last.y, to.x, to.y, 0.6f);
                last = to;
            }
        }
        return;
    }
    for (int i = 0; i < 4; ++i)
        p.oval(c, k.x + 13 * (roll(k, 20 + i) - 0.5f), k.y + 11 * (roll(k, 30 + i) - 0.5f), 0.9f, 0.9f, kInk, 0.5f);
}

} // namespace

const Art kAshen = [] {
    Art a;
    a.ground = ashenGround;
    a.border = ashBorder;
    a.mark = ashenMark;
    a.spacing = {25.0f, 0.75f};
    a.tint = 0xb0aaa2;
    a.ink = ashenInk;
    a.inkSpacing = {32.0f, 0.85f};
    a.room = 18;
    return a;
}();
const Art kLavaField = [] {
    Art a;
    a.ground = lavaFieldGround;
    a.border = crustBorder;
    a.mark = lavaFieldMark;
    a.spacing = {38.0f, 0.55f};
    a.tint = 0xb78878;
    a.texture = lavaFieldTexture;
    a.ink = lavaFieldInk;
    a.inkSpacing = {21.0f, 0.75f};
    return a;
}();
const Art kMoltenLava = [] {
    Art a;
    a.ground = moltenGround;
    a.border = moltenBorder;
    a.tint = 0xe07a4c;
    a.texture = moltenTexture;
    return a;
}();
const Art kBurntForest = [] {
    Art a;
    a.ground = burntForestGround;
    a.border = ashBorder;
    a.mark = burntForestMark;
    a.spacing = {17.5f, 1.0f};
    a.tint = 0xa79b91;
    a.ink = burntForestInk;
    a.inkSpacing = {21.0f, 1.0f};
    a.room = 9;
    a.glades = true;
    return a;
}();
const Art kSulfurSprings = [] {
    Art a;
    a.ground = sulfurGround;
    a.border = ashBorder;
    a.mark = sulfurSpringsMark;
    a.spacing = {21.0f, 0.75f};
    a.tint = 0xe2cd7c;
    a.ink = sulfurSpringsInk;
    a.inkSpacing = {24.0f, 0.8f};
    a.room = 20;
    return a;
}();

} // namespace dnd::paint
