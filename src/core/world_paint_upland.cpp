// Terrains of the heights and the north, in both looks.
#include "core/world_paint_art.h"

namespace dnd::paint {

namespace {

using Mark = Piece::Mark;

float roll(const Mark& k, int which) { return Piece::rollOf(k.h, which); }

// Like Piece::shaded, for shapes of more than one color: `look` gives how much it covers and the color there.
template <class Look>
void colored(const Piece& p, Canvas& c, float x0, float y0, float x1, float y1, const Look& look) {
    const PaintRect& r = p.r_;
    const int ax = std::max(r.x, floorOf(x0)), bx = std::min(r.x + r.w, floorOf(x1) + 1);
    const int ay = std::max(r.y, floorOf(y0)), by = std::min(r.y + r.h, floorOf(y1) + 1);
    for (int y = ay; y < by; ++y)
        for (int x = ax; x < bx; ++x) {
            const std::pair<float, Rgb> at = look(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f);
            if (at.first > 0) c.blend(x - r.x, y - r.y, packed(at.second), at.first);
        }
}

// The thin dark edge around a shape, `inside` pixels from its outline.
Rgb edged(const Rgb& color, float light, float inside) {
    return lit(color, Piece::kEdgeLight + (light - Piece::kEdgeLight) * ramp(0.4f, 1.6f, inside));
}

// ---- Snowy mountains

// Scree and bare rock with snow lying between; toward a border the snow shrinks to nothing and leaves the scree.
Rgb snowyMountainsGround(const Spot& s) {
    const Rgb scree = s.base(0x85857f, 0x9d9c94, 0.16f);
    const float lie = fbm(s.seed + 300, (s.x + s.y * 0.5f) / 44, (s.y - s.x * 0.2f) / 24) + s.fine * 0.03f - 0.40f -
                      0.7f * ramp(0.98f, 0.62f, s.amount);
    if (lie < -0.04f) return scree;
    const Rgb snow = mix(rgb(0xc3cfdb), rgb(0xe9eef2), ramp(0.0f, 0.16f, lie));
    return mix(lit(scree, 1 - 0.12f * ramp(-0.04f, 0, lie)), snow, ramp(-0.01f, 0.035f, lie));
}

// One steep peak on (x, y): bare rock, and snow from its top down in tongues that follow the slope.
void snowyPeak(const Piece& p, Canvas& c, float x, float y, float W, float H, std::uint32_t h) {
    const auto r = [h](int n) { return Piece::rollOf(h, n); };
    const float peak = x + (r(1) - 0.5f) * W * 0.4f, slant = (r(2) - 0.35f) * W * 0.6f, turns = 2.0f + 1.2f * r(3);
    const float low = 0.32f + 0.14f * r(4), warm = r(5); // how far down the snow comes
    const auto stands = [&](float px) {
        const float wide = px < peak ? peak - x + W : x + W - peak;
        const float high = H * (1 - std::pow(std::abs(px - peak) / wide, 0.9f));
        return high + (noise(h, px / 3.4f, 1) - 0.5f) * 5 * std::min(1.0f, high / 8);
    };
    const Rgb litRock = mix(rgb(0x9c9a98), rgb(0xa39c90), warm), darkRock = mix(rgb(0x72747b), rgb(0x7a7570), warm);
    colored(p, c, x - W * 1.1f, y - H * 1.1f - 3, x + W * 1.1f, y + 4, [&](float px, float py) {
        const float up = y - py, inside = (stands(px) - up) * 0.55f;
        const float cover =
            std::clamp(inside + 0.5f, 0.0f, 1.0f) * ramp(-3.5f, 4.0f, up + (noise(h + 5, px / 4, 3) - 0.5f) * 5);
        if (cover <= 0) return std::pair{0.0f, Rgb{}};
        const float down = std::clamp(1 - up / H, 0.0f, 1.0f);
        // The main ridge wanders down toward the viewer; lesser ones fan out from the top on both sides.
        const float across =
            px - (peak + slant * down + (noise(h + 2, py / 5, 2) - 0.5f) * 7 * std::min(1.0f, down * 3));
        const float lane = across / (W * (0.25f + 0.85f * down));
        const float fan = std::abs(lane) * turns + (noise(h + 7, px / 7, py / 7) - 0.5f) * 0.9f;
        const float flank = fan - std::floor(fan), shady = std::clamp(across + 0.5f, 0.0f, 1.0f);
        const float crease = fan > 0.9f ? ramp(0.20f, 0.04f, flank) * ramp(0.10f, 0.3f, down) : 0.0f;
        const float grain = noise(h + 9, px / 1.7f, py / 2.6f) - 0.5f;
        const float rock = 1.12f - 0.24f * flank + shady * (0.40f * flank - 0.26f) + grain * 0.14f - 0.32f * crease;
        const float tongue = noise(h + 11, lane * 2.8f + 40, down * 1.2f) - 0.5f;
        const float hem = low + 0.06f * shady + 0.80f * tongue + 0.05f * grain - 0.10f * ramp(5, 1, std::abs(across));
        const float snow = ramp(-0.8f, 0.8f, (1 - down - hem) * H) * (1 - 0.5f * crease * ramp(0.25f, 0.5f, down));
        const Rgb stone = lit(mix(litRock, darkRock, shady), rock);
        const Rgb white =
            mix(lit(rgb(0xf4f7f9), 1.02f - 0.10f * flank), lit(rgb(0xa9bbd0), 0.90f + 0.18f * flank), shady);
        const float ridge = 1 - 0.26f * std::clamp(1.1f - std::abs(across), 0.0f, 1.0f);
        return std::pair{cover, edged(mix(stone, white, snow), ridge, inside)};
    });
}

void snowyMountainsMark(const Piece& p, Canvas& c, const Mark& k) {
    const float kind = roll(k, 1), a = roll(k, 2), b = roll(k, 3), s = k.size;
    const bool crag = kind < 0.24f;
    const float W = (crag ? 11 + 4 * a : 20 + 7 * a) * s, H = (crag ? 14 + 6 * b : 32 + 12 * b) * s;
    const float way = roll(k, 5) < 0.5f ? -1.0f : 1.0f;
    p.oval(c, k.x + W * 0.45f, k.y - 0.5f, W * 1.15f, W * 0.26f, 0x25303c, 0.42f, true);
    if (kind > 0.48f) snowyPeak(p, c, k.x + way * W * 0.58f, k.y - 2, W * 0.72f, H * (0.58f + 0.16f * a), k.h + 21);
    snowyPeak(p, c, k.x, k.y, W, H, k.h);
    if (kind > 0.80f) snowyPeak(p, c, k.x - way * W * 0.60f, k.y + 1.5f, W * 0.5f, H * (0.36f + 0.14f * b), k.h + 42);
}

// A tall peak, white down to a jagged line, hatched only on the rock below it.
void snowyMountainsInk(const Piece& p, Canvas& c, const Mark& k) {
    const float u = roll(k, 1), v = roll(k, 2), r = (10 + 4 * u) * k.size, h = (18 + 9 * v) * k.size;
    const auto pen = [&](float x0, float y0, float x1, float y1, float a = 0.9f) {
        p.line(c, k.x + x0, k.y + y0, k.x + x1, k.y + y1, 1.25f, kInk, a);
    };
    p.triangle(c, k.x - r, k.x + r, k.x, k.y - h, k.y, 0xd8ccae, 1);
    const float hem = 0.50f + 0.08f * (roll(k, 3) - 0.5f); // part of the height the snow comes down
    p.triangle(c, k.x - r * hem, k.x + r * hem, k.x, k.y - h, k.y - h * (1 - hem), 0xf6eedb, 1);
    pen(-r, 0, 0, -h);
    pen(0, -h, r, 0);
    constexpr int kTeeth = 6;
    float ox = -r * hem, oy = -h * (1 - hem);
    for (int i = 1; i <= kTeeth; ++i) {
        const float t = 2 * static_cast<float>(i) / kTeeth - 1;
        const float dip = i == kTeeth ? 0.0f : (i & 1 ? 0.14f : -0.05f) + 0.08f * (roll(k, 10 + i) - 0.5f);
        const float nx = r * hem * t, ny = -h * (1 - hem - dip);
        pen(ox, oy, nx, ny, 0.8f);
        ox = nx;
        oy = ny;
    }
    for (int i = 0; i < 3; ++i) {
        const float t = hem + 0.12f + 0.15f * static_cast<float>(i);
        pen(r * t, -h * (1 - t), r * t * 0.55f, -h * (1 - t) + 4 + t * 2, 0.7f);
    }
    pen(r * 0.12f, -h * 0.86f, r * 0.2f, -h * 0.66f, 0.55f); // the ridge in the snow
}

// ---- Snowy forest

// Trodden, shaded snow under the trees, bluer and darker than the open snow.
Rgb snowyForestGround(const Spot& s) {
    const float shade = fbm(s.seed + 310, s.x / 34, s.y / 22);
    const Rgb out = mix(s.base(0xcdd8e1, 0xdfe6eb, 0.05f), rgb(0xaebdcb), ramp(0.42f, 0.72f, shade) * 0.8f);
    return mix(out, rgb(0xc3cfd8), ramp(0.7f, 0.4f, s.amount) * 0.6f);
}
float snowyForestBorder(const Piece& p, float amount, float w, float x, float y) {
    return p.coldBorder(amount, w, x, y, Ground::Snow); // whole patches of snow, as the open snow has them
}

// A conifer with snow lying on its boughs; their undersides and tips stay green. `load`: how much of each tier is
// under snow.
void snowyConifer(const Piece& p, Canvas& c, const Mark& k, float load) {
    const float kind = roll(k, 1), a = roll(k, 2), b = roll(k, 3), x = k.x, y = k.y;
    float w = 6.4f + 1.6f * a, h = 20 + 6 * b, tiers = 4.4f;
    if (kind < 0.24f) { // slim
        w = 4.8f + 1.0f * a;
        h = 22 + 7 * b;
        tiers = 5.4f;
    } else if (kind < 0.44f) { // broad
        w = 8.2f + 1.6f * a;
        h = 20 + 5 * b;
        tiers = 3.8f;
    } else if (kind < 0.62f) { // young
        w = 4.2f + 1.2f * a;
        h = 10 + 4 * b;
        tiers = 2.8f;
    }
    w *= k.size;
    h *= k.size;
    const float lop = (roll(k, 9) - 0.5f) * 0.3f, lean = (roll(k, 8) - 0.5f) * 1.8f;
    if (p.m_.above)
        return p.coniferCrown(
            c, x, y, (kind > 0.44f && kind < 0.62f ? 4.6f + 1.4f * a : 6.8f + 3.2f * a * b + 1.4f * b) * k.size,
            p.leafOf(k, 0x3b5744, 0x55704f, 0x5b7f74), k.h, load * 1.2f);
    const Rgb leaf = rgb(p.leafOf(k, 0x3b5744, 0x55704f, 0x5b7f74)), white = rgb(0xf1f5f8), blue = rgb(0xb3c4d6);
    p.oval(c, x + w * 0.55f, y + 0.4f, w * 1.25f, std::max(1.8f, w * 0.38f), load > 0.4f ? 0x3f5a74 : 0x1c2410, 0.5f,
           true);
    p.trunk(c, x, y, 4, 1.7f);
    const float foot = y - 2.2f * k.size, top = foot - h;
    colored(p, c, x - w * 1.4f - 2, top - 1, x + w * 1.4f + 2, foot + 3, [&](float px, float py) {
        const float t = (py - top) / h, dx = px - x - lean * (1 - t), out = std::abs(dx) / w;
        const float step = std::max(0.0f, t * tiers - 0.35f * out), tier = step - std::floor(step);
        const float grown = (std::floor(step) + 0.35f + 0.65f * tier) / tiers; // each tier starts narrower again
        const float half = w * (dx < 0 ? 1 - lop : 1 + lop) * std::min(1.06f, grown * 1.04f) +
                           (noise(k.h, py / 1.5f, dx < 0 ? 0.0f : 5.0f) - 0.5f) * 2.2f;
        const float inside = std::min({half - std::abs(dx), (py - top) * 0.6f, foot + 1.6f - 1.4f * (1 - out) - py});
        const float cover = std::clamp(inside + 0.5f, 0.0f, 1.0f);
        if (cover <= 0) return std::pair{0.0f, Rgb{}};
        const float needles = noise(k.h + 9, (px + std::abs(px - x) * 0.4f) / 1.5f, py / 2.4f) - 0.5f;
        const float dark = ramp(-0.35f, 0.5f, dx / w);
        const Rgb green = lit(leaf, 1.12f - 0.32f * dark - 0.40f * ramp(0.34f, 0.02f, tier) + 0.34f * needles);
        const float hem = load - 0.10f * dark - 0.12f * out;
        const float snow = ramp(0.06f, 0.18f, tier) * ramp(hem + 0.10f, hem - 0.08f, tier + needles * 0.55f);
        return std::pair{cover, edged(mix(green, mix(white, blue, dark * 0.85f), snow), 1, inside)};
    });
}

// A leafless tree: boughs going up and out, thinner each time, with a little snow along them.
void bareTree(const Piece& p, Canvas& c, const Mark& k) {
    const float h = (15 + 6 * roll(k, 2)) * k.size, x = k.x, y = k.y, bend = (roll(k, 3) - 0.5f) * 3;
    const float mx = x + bend * 0.5f, my = y - h * 0.45f, tx = x + bend, ty = y - h;
    if (p.m_.above) return p.bareCrown(c, x, y, h * 0.55f, 0x5a5652, 0x3f5a74, k.h);
    p.oval(c, x + 3, y + 0.4f, 7, 2, 0x3f5a74, 0.45f, true);
    const auto bough = [&](float x0, float y0, float x1, float y1, float width) {
        p.line(c, x0, y0, x1, y1, width, 0x4a4744, 0.95f);
        p.line(c, x0 - 0.5f, y0 - 0.6f, x1 - 0.4f, y1 - 0.5f, width * 0.4f, 0xd9dfe2, 0.75f);
    };
    bough(x, y, mx, my, 2.5f);
    bough(mx, my, tx, ty, 1.6f);
    for (int i = 0; i < 5; ++i) {
        const float t = 0.36f + 0.13f * static_cast<float>(i), way = i & 1 ? 1.0f : -1.0f;
        const float bx = x + bend * t, by = y - h * t,
                    len = h * (0.44f - 0.30f * (t - 0.3f)) * (0.8f + 0.4f * roll(k, 20 + i));
        const float ex = bx + way * len * 0.62f, ey = by - len * 0.62f;
        bough(bx, by, ex, ey, 1.3f);
        const float fx = bx + (ex - bx) * 0.55f, fy = by + (ey - by) * 0.55f;
        p.line(c, fx, fy, fx + way * len * 0.12f, fy - len * 0.42f, 0.9f, 0x4a4744, 0.9f);
        p.line(c, fx, fy, fx + way * len * 0.42f, fy - len * 0.08f, 0.9f, 0x4a4744, 0.8f);
    }
}

void snowyForestMark(const Piece& p, Canvas& c, const Mark& k) {
    // Past the snow's end the trees have only a dusting.
    const bool snowed = p.lies(k.ground, k.x, k.y);
    const float load = (snowed ? 0.56f : 0.24f) + 0.20f * roll(k, 12);
    if (snowed && roll(k, 7) < 0.045f)
        bareTree(p, c, k);
    else
        snowyConifer(p, c, k, load);
}

// A fir heavy with snow: hanging boughs left white, only their undersides drawn.
void snowyForestInk(const Piece& p, Canvas& c, const Mark& k) {
    const float w = (5.2f + 1.6f * roll(k, 1)) * k.size, h = (15 + 6 * roll(k, 2)) * k.size, x = k.x, y = k.y + 4;
    const auto pen = [&](float x0, float y0, float x1, float y1, float a = 0.9f) {
        p.line(c, x + x0, y + y0, x + x1, y + y1, 1.25f, kInk, a);
    };
    p.triangle(c, x - w, x + w, x, y - h, y, 0xf5eedc, 1);
    pen(0, 0, 0, 3);
    for (int i = 1; i <= 3; ++i) {
        const float f = static_cast<float>(i) / 3, wide = w * (0.3f + 0.7f * f), foot = -h * (1 - f);
        const float from = i == 1 ? 0.0f : wide * 0.36f, top = i == 1 ? -h : foot - h * 0.26f;
        for (const float side : {-1.0f, 1.0f}) {
            pen(side * from, top, side * wide, foot);
            pen(side * wide, foot, side * wide * 0.45f, foot - 1.2f); // a sagging hem
            pen(side * wide * 0.45f, foot - 1.2f, 0, foot + 0.4f);
        }
        pen(wide * 0.30f, foot + 1.2f, wide * 0.62f, foot + 1.0f, i < 3 ? 0.55f : 0.0f);
    }
}

// ---- Autumn forest

// Which color a grove has turned to at a place.
Rgb turnedLeaf(std::uint32_t seed, float x, float y, float stray) {
    const float v = noise(seed + 320, x / 74, y / 74) * 0.7f + noise(seed + 321, x / 31, y / 31) * 0.3f + stray;
    Rgb out = mix(rgb(0x6a6d36), rgb(0x8f7a3b), ramp(0.28f, 0.40f, v));
    out = mix(out, rgb(0x8f6a3c), ramp(0.46f, 0.55f, v));
    return mix(out, rgb(0x7f4c33), ramp(0.60f, 0.70f, v));
}

Rgb autumnForestGround(const Spot& s) {
    const Rgb leaves = turnedLeaf(s.seed, s.x, s.y, 0);
    const float litter = noise(s.seed + 322, s.x / 9, s.y / 6);
    Rgb out = mix(s.base(0x736a38, 0x887a42, 0.16f), leaves, 0.26f + 0.24f * litter);
    return mix(rgb(0x77803c), out, ramp(0.35f, 0.8f, s.amount));
}

// The leafy wood's trees, each grove in its own color.
void autumnForestMark(const Piece& p, Canvas& c, const Mark& k) {
    const float a = roll(k, 2), b = roll(k, 3), x = k.x, y = k.y, s = k.size;
    const Rgb tone = turnedLeaf(p.m_.seed, x, y, (roll(k, 4) - 0.5f) * 0.14f);
    const std::uint32_t leaf = packed(lit(tone, 0.92f + 0.16f * roll(k, 6)));
    if (p.m_.above) return p.treetop(c, k, leaf, 0.08f);
    float kind = roll(k, 1) - (s < 0.9f ? 0.30f : 0.10f);
    if (kind < 0) { // bushes stand mostly where the wood ends
        p.bush(c, x, y, (3.6f + 1.8f * a) * s, shade(leaf, 0.92), k.h);
        if (b > 0.4f) p.bush(c, x + 5.5f * s, y + 1.6f, (2.8f + 1.4f * b) * s, leaf, k.h + 5);
        return;
    }
    kind = roll(k, 12);
    if (kind < 0.40f) { // egg-shaped
        const float rx = (5.6f + 2.0f * a) * s, ry = (7.6f + 3.2f * b) * s, stem = (3.0f + 1.6f * a) * s;
        p.footShadow(c, x, y, rx);
        p.trunk(c, x, y, stem + 2, 1.7f);
        p.foliage(c, x, y - stem - ry * 0.85f, rx, ry, leaf, k.h, 0.22f, 0.8f);
    } else if (kind < 0.66f) { // round
        const float rx = (6.4f + 2.4f * a) * s, ry = rx * (0.82f + 0.16f * b), stem = (3.4f + 1.6f * b) * s;
        p.footShadow(c, x, y, rx);
        p.trunk(c, x, y, stem + 2, 1.9f);
        p.foliage(c, x, y - stem - ry * 0.8f, rx, ry, leaf, k.h, 0.32f);
    } else if (kind < 0.90f) { // an old one: boughs beside and over each other
        const float r0 = (5.4f + 1.6f * a) * s, stem = (4.2f + 1.6f * b) * s, lean = b < 0.5f ? -1.0f : 1.0f;
        const float top = y - stem - r0;
        p.footShadow(c, x, y, r0 * 1.6f);
        p.trunk(c, x, y, stem + 4, 2.6f);
        p.foliage(c, x + lean * r0 * 0.85f, top + r0 * 0.15f, r0 * 0.95f, r0 * 0.76f, shade(leaf, 0.93), k.h + 1,
                  0.32f);
        p.foliage(c, x - lean * r0 * 0.9f, top + r0 * 0.3f, r0 * 0.85f, r0 * 0.7f, shade(leaf, 0.97), k.h + 2, 0.32f);
        p.foliage(c, x - lean * r0 * 0.1f, top - r0 * 0.4f, r0 * 1.05f, r0 * 0.88f, shade(leaf, 1.05), k.h + 3, 0.32f);
    } else { // slender
        const float rx = (3.6f + 1.0f * a) * s, ry = (9.0f + 2.8f * b) * s, stem = 2.6f * s;
        p.footShadow(c, x, y, rx);
        p.trunk(c, x, y, stem + 2, 1.5f);
        p.foliage(c, x, y - stem - ry * 0.9f, rx, ry, shade(leaf, 0.95), k.h, 0.2f, 0.6f);
    }
}

// A thinning crown on a forked stem, with leaves falling from it.
void autumnForestInk(const Piece& p, Canvas& c, const Mark& k) {
    const float r = (6.5f + 3 * roll(k, 1)) * k.size, x = k.x, y = k.y;
    const auto pen = [&](float x0, float y0, float x1, float y1, float a = 0.9f) {
        p.line(c, x + x0, y + y0, x + x1, y + y1, 1.25f, kInk, a);
    };
    p.oval(c, x, y, r * 0.98f, r * 0.86f, 0xdfc28d, 1);
    constexpr int kLobes = 7;
    for (int i = 0; i < kLobes; ++i) { // the crown's scallops, one of them gone
        if (i == static_cast<int>(roll(k, 3) * 3)) continue;
        const float a = 6.28318f * (static_cast<float>(i) + roll(k, 2)) / kLobes;
        const float bx = std::cos(a) * r * 0.72f, by = std::sin(a) * r * 0.6f, br = r * 0.42f;
        for (int s = 0; s < 6; ++s) {
            const float q = a - 1.25f + 2.5f * static_cast<float>(s) / 6, n = q + 2.5f / 6;
            pen(bx + std::cos(q) * br, by + std::sin(q) * br, bx + std::cos(n) * br, by + std::sin(n) * br);
        }
    }
    pen(0, r + 4, 0, r * 0.1f);
    pen(0, r * 0.45f, -r * 0.42f, -r * 0.2f, 0.7f);
    pen(0, r * 0.25f, r * 0.42f, -r * 0.3f, 0.7f);
    for (int i = 0; i < 3; ++i) { // fallen leaves
        const float lx = r * (0.5f + 0.5f * static_cast<float>(i)) * (i == 1 ? -1.0f : 1.0f);
        const float ly = r + 1 + 4 * roll(k, 20 + i);
        pen(lx, ly, lx + 1.6f, ly - 1.0f, 0.75f);
    }
}

// ---- Rocky steppe

// Short dry grass, paler where the wind has worn it down to the earth.
Rgb steppeGround(const Spot& s) {
    const float worn = fbm(s.seed + 330, (s.x + s.y * 0.4f) / 70, (s.y - s.x * 0.15f) / 26);
    Rgb out = s.base(0x99955a, 0xb0a96b, 0.12f);
    out = mix(out, rgb(0xb8b07c), ramp(0.52f, 0.72f, worn) * 0.75f);
    return mix(out, rgb(0x868a52), ramp(0.44f, 0.26f, worn) * 0.6f);
}

// A clump of short grass, all of it leaning with the wind.
void steppeGrass(const Piece& p, Canvas& c, float x, float y, float r, std::uint32_t h) {
    if (p.m_.above) return p.topTuft(c, x, y, r, 0x6c6a35, 0xc4b87a, h);
    p.oval(c, x + r * 0.3f, y, r, std::max(1.2f, r * 0.24f), 0x3f3c1c, 0.28f, true);
    const int n = 5 + static_cast<int>(h >> 11 & 3);
    for (int i = 0; i < n; ++i) {
        const float s = 2 * (static_cast<float>(i) + Piece::rollOf(h, 60 + i)) / static_cast<float>(n) - 1;
        const float len = r * (1.25f - 0.5f * std::abs(s)) * (0.7f + 0.5f * Piece::rollOf(h, 70 + i));
        const float foot = x + s * r * 0.55f, mid = foot + s * r * 0.15f + len * 0.15f, tip = mid + len * 0.45f;
        p.line(c, foot, y, mid, y - len * 0.6f, 1.1f, i & 1 ? 0x6c6a35 : 0x7d7a3e, 0.85f);
        p.line(c, mid, y - len * 0.6f, tip, y - len, 0.8f, i & 1 ? 0x6c6a35 : 0xcfc386, 0.85f);
    }
}

// A block of rock: a flat top seen a little from above, a lit left face and a dark right one, cracked in layers.
void block(const Piece& p, Canvas& c, float x, float y, float W, float H, const Rgb& rock, std::uint32_t h) {
    const auto r = [h](int n) { return Piece::rollOf(h, n); };
    const float tilt = (r(1) - 0.5f) * 0.35f, corner = -0.05f + 0.45f * r(2), lean = (r(3) - 0.5f) * 0.3f;
    colored(p, c, x - W * 1.2f - 1, y - H * 1.3f - 2, x + W * 1.2f + 1, y + 2, [&](float px, float py) {
        const float up = y - py, s = (px - x - lean * up) / W, out = std::min(1.0f, std::abs(s));
        const float high = H * (1 + tilt * s) * (1 - std::pow(out, 3.6f)) + (noise(h, px / 2.8f, 1) - 0.5f) * 1.8f;
        const float inside = std::min({high - up, (1 - std::abs(s)) * W, up + 1.0f - 0.9f * s * s});
        const float cover = std::clamp(inside + 0.5f, 0.0f, 1.0f);
        if (cover <= 0) return std::pair{0.0f, Rgb{}};
        const float brow = std::max(1.6f, H * 0.26f) * (1 - 0.5f * s * s) + (noise(h + 1, px / 3, 2) - 0.5f) * 1.6f;
        const float turn = corner + (noise(h + 2, up / 3, 3) - 0.5f) * 0.35f;
        const float layer = ramp(0.16f, 0.04f, std::abs(noise(h + 3, px / 11 + tilt * up, up / 2.6f) - 0.5f));
        const float front = (s < turn ? 0.98f : 0.70f) - 0.16f * layer;
        const float light = front + (1.20f - front) * ramp(brow + 0.5f, brow - 0.5f, high - up) +
                            (noise(h + 5, px / 1.8f, py / 1.8f) - 0.5f) * 0.12f;
        return std::pair{cover, edged(rock, light, inside)};
    });
}

// Rock breaking through the ground: a few blocks leaning together, no two of a height, with rubble at the foot.
void outcrop(const Piece& p, Canvas& c, float x, float y, float W, std::uint32_t h) {
    if (p.m_.above) {
        const std::uint32_t stone = packed(mix(rgb(0x9c9684), rgb(0xa59a82), Piece::rollOf(h, 41)));
        for (int i = 0; i < 4; ++i) { // the biggest last, over the others
            const float turn = 6.2831853f * (static_cast<float>(i) / 3 + 0.2f * Piece::rollOf(h, 50 + i)),
                        out = i < 3 ? W * 0.62f : 0;
            p.topStone(c, x + std::cos(turn) * out, y + std::sin(turn) * out,
                       W * (i < 3 ? 0.30f + 0.2f * Piece::rollOf(h, 54 + i) : 0.58f), stone,
                       h + static_cast<std::uint32_t>(i), {0.45f, W * 0.12f, true, 0, 0x33301a});
        }
        return;
    }
    const auto r = [h](int n) { return Piece::rollOf(h, n); };
    const Rgb rock = mix(rgb(0x9c9684), rgb(0xa59a82), r(41));
    const float way = r(42) < 0.5f ? -1.0f : 1.0f;
    p.oval(c, x + W * 0.35f, y + 0.4f, W * 1.35f, std::max(1.8f, W * 0.28f), 0x33301a, 0.42f, true);
    if (r(43) > 0.35f) block(p, c, x - way * W * 0.42f, y - 1.6f, W * 0.40f, W * (0.55f + 0.3f * r(44)), rock, h + 1);
    block(p, c, x + way * W * 0.10f, y, W * 0.56f, W * (0.72f + 0.35f * r(45)), rock, h + 2);
    block(p, c, x + way * W * 0.66f, y + 0.8f, W * 0.42f, W * (0.34f + 0.2f * r(46)), rock, h + 3);
    if (r(47) > 0.4f) block(p, c, x - way * W * 0.62f, y + 1.6f, W * 0.28f, W * 0.24f, rock, h + 4);
}

void steppeMark(const Piece& p, Canvas& c, const Mark& k) {
    const float a = roll(k, 2), b = roll(k, 3), x = k.x, y = k.y, s = k.size, way = b < 0.5f ? -1.0f : 1.0f;
    // Rocks lie together in some stretches, shrubs keep to others, and much of it is only grass.
    const float stony = fbm(p.m_.seed + 331, x / 60, y / 60) + (roll(k, 1) - 0.5f) * 0.45f;
    const std::uint32_t stone = packed(mix(rgb(0xa09a88), rgb(0xaca088), roll(k, 6)));
    if (stony > 0.64f || p.aloneIn(k)) {
        const float W = (7 + 11 * a * a) * s;
        outcrop(p, c, x, y, W, k.h);
        p.boulder(c, x + way * W * 1.4f, y + 2.6f, (2.4f + 1.4f * b) * s, (1.4f + 0.8f * a) * s, stone, k.h + 3);
        steppeGrass(p, c, x - way * W * 0.9f, y + 1.6f, 3.2f * s, k.h + 4);
    } else if (stony > 0.53f) { // flat stones, half sunk
        const float rx = (3.2f + 3.2f * a) * s, ry = rx * (0.36f + 0.16f * b);
        p.footShadow(c, x, y, rx * 0.9f);
        p.boulder(c, x, y, rx, ry, stone, k.h);
        if (b > 0.3f) p.boulder(c, x + way * rx * 1.6f, y + 1.8f, rx * 0.55f, ry * 0.7f, stone, k.h + 1);
        if (a > 0.6f) p.boulder(c, x - way * rx * 1.3f, y - 2.6f, rx * 0.4f, ry * 0.6f, stone, k.h + 2);
    } else if (stony < 0.31f && s > 0.8f) {
        const std::uint32_t leaf = packed(mix(rgb(0x868a4e), rgb(0xa0975a), a));
        p.shrub(c, x, y, (3.4f + 3.2f * b * b) * s, leaf, k.h);
        if (a > 0.55f) p.shrub(c, x - 7 * s, y + 3, (2.8f + a) * s, shade(leaf, 0.95), k.h + 7);
    } else if (s > 0.76f && a < 0.88f) {
        const float r = (4.4f + 2.6f * b) * s;
        steppeGrass(p, c, x, y, r, k.h);
        if (a > 0.25f) steppeGrass(p, c, x + r * 1.8f, y - 1.8f, r * 0.7f, k.h + 1);
        if (a > 0.5f) steppeGrass(p, c, x - r * 1.5f, y + 2.2f, r * 0.8f, k.h + 2);
    }
}

// Flat stones, and grass bent by the wind.
void steppeInk(const Piece& p, Canvas& c, const Mark& k) {
    const float u = roll(k, 1), v = roll(k, 2), x = k.x, y = k.y;
    const auto pen = [&](float x0, float y0, float x1, float y1, float a = 0.9f) {
        p.line(c, x + x0, y + y0, x + x1, y + y1, 1.25f, kInk, a);
    };
    if (u < 0.45f && !p.aloneIn(k)) {
        for (int i = -1; i <= 1; ++i) {
            const float f = static_cast<float>(i) * 2.4f, tall = 4.5f + 2 * roll(k, 10 + i);
            pen(f, 0, f + 0.8f, -tall * 0.6f, 0.75f);
            pen(f + 0.8f, -tall * 0.6f, f + 3.2f, -tall, 0.75f);
        }
        return;
    }
    const auto rock = [&](float cx, float cy, float w, float h, std::uint32_t salt) {
        const float l = cx - w * (0.45f + 0.2f * Piece::rollOf(salt, 30)),
                    r = cx + w * (0.3f + 0.3f * Piece::rollOf(salt, 31));
        const float low = h * (0.65f + 0.25f * Piece::rollOf(salt, 32));
        using At = std::pair<float, float>;
        const std::array<At, 4> at = {At{cx - w, cy}, At{l, cy - h}, At{r, cy - low}, At{cx + w, cy}};
        p.shape(c, x + cx - w, y + cy - h, x + cx + w, y + cy, 0xdfcfa2, [&](float px, float py) {
            float in = 9;
            for (std::size_t i = 0; i < 4; ++i) {
                const auto& [ax, ay] = at[i];
                const auto& [bx, by] = at[(i + 1) % 4];
                const float ex = bx - ax, ey = by - ay;
                in = std::min(in, (ex * (py - y - ay) - ey * (px - x - ax)) / std::sqrt(ex * ex + ey * ey));
            }
            return std::clamp(in + 0.5f, 0.0f, 1.0f);
        });
        for (std::size_t i = 0; i < 4; ++i)
            pen(at[i].first, at[i].second, at[(i + 1) % 4].first, at[(i + 1) % 4].second, i == 3 ? 0.6f : 0.9f);
        pen(r, cy - low, r - w * 0.15f, cy - low * 0.25f, 0.7f); // the edge of its shaded side
        pen(r + w * 0.25f, cy - low * 0.55f, r + w * 0.16f, cy - low * 0.12f, 0.55f);
    };
    const float w = (4.5f + 5 * v) * k.size;
    if (v > 0.4f) rock(w * 1.1f, -2.5f, w * 0.55f, w * 0.5f, k.h + 1);
    rock(0, 0, w, w * 0.72f, k.h);
}

} // namespace

const Art kSnowyMountains = [] {
    Art a;
    a.ground = snowyMountainsGround;
    a.mark = snowyMountainsMark;
    a.spacing = {28, 0.95f};
    a.tint = 0xd3d2c6;
    a.ink = snowyMountainsInk;
    a.inkSpacing = {32, 0.95f};
    a.room = 22;
    return a;
}();
const Art kSnowyForest = [] {
    Art a;
    a.ground = snowyForestGround;
    a.border = snowyForestBorder;
    a.mark = snowyForestMark;
    a.spacing = {13, 1};
    a.tint = 0xdfe2d8;
    a.ink = snowyForestInk;
    a.inkSpacing = {18, 1};
    a.room = 9;
    a.glades = true;
    a.beach = false;
    return a;
}();
const Art kAutumnForest = [] {
    Art a;
    a.ground = autumnForestGround;
    a.mark = autumnForestMark;
    a.spacing = {13, 1};
    a.tint = 0xd0b47e;
    a.ink = autumnForestInk;
    a.inkSpacing = {22, 1};
    a.room = 9;
    a.glades = true;
    return a;
}();
const Art kSteppe = [] {
    Art a;
    a.ground = steppeGround;
    a.mark = steppeMark;
    a.spacing = {24, 0.72f};
    a.tint = 0xd3c88e;
    a.ink = steppeInk;
    a.inkSpacing = {29, 0.75f};
    return a;
}();

} // namespace dnd::paint
