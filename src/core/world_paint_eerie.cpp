// The sea where it is strange, in both looks.
#include "core/world_paint_art.h"

namespace dnd::paint {

namespace {

using Mark = Piece::Mark;
using Vec = Piece::Vec;

constexpr float kPi = 3.14159f;

// ---- Shared by all four

float roll(const Mark& k, int which) { return Piece::rollOf(k.h, which); }
bool inked(const Piece& p) { return p.m_.look == PaintLook::Ink; }

// Whether a place is in a patch hardly bigger than one picture.
bool smallPatch(const Piece& p, const Mark& k) {
    int out = 0;
    for (int i = 0; i < 8; ++i) {
        const float turn = kPi * static_cast<float>(i) / 4;
        out += p.amountAt(k.ground, k.x + 44 * std::cos(turn), k.y + 44 * std::sin(turn)) < 0.5f;
    }
    return out >= 6;
}

// Whether this picture comes first of those of its terrain that stand closer than `apart`. The big things are drawn
// only there: so they keep their distance, and any patch, however small, has one, away from its border if it can. None
// stands out where the terrain's own water has given way, unless the patch is too small for anything better.
constexpr float kWellIn = 0.60f;
bool leads(const Piece& p, const Mark& k, const Art& art, float apart) {
    const bool ink = inked(p);
    const auto [gap, chance] = ink ? art.inkSpacing : art.spacing;
    const float loose = ink ? 0.6f : 1.0f, from = (1 - loose) / 2; // as in Piece::drawMarks
    const float some = static_cast<float>(std::clamp(p.m_.blend, 0.0, 1.0)) * 0.42f;
    const auto rank = [](std::uint32_t h, float amount) {
        return Piece::rollOf(h, 40) + 1.5f * std::min(0.85f, amount);
    };
    const float here = p.amountAt(k.ground, k.x, k.y), own = rank(k.h, here);
    const bool out = here < kWellIn;
    if (here < 0.48f || (out && !smallPatch(p, k))) return false;
    const int reach = static_cast<int>(apart / gap) + 1, row = floorOf(k.y / gap);
    for (int j = row - reach; j <= row + reach; ++j) {
        const float shift = j & 1 ? 0.5f : 0.0f;
        const int col = floorOf(k.x / gap - shift);
        for (int i = col - reach; i <= col + reach; ++i) {
            const std::uint32_t h = hashOf(p.m_.seed + 200 + static_cast<std::uint32_t>(k.ground), i, j);
            if (h == k.h || unitOf(h * 2654435761u >> 8) >= chance) continue;
            const float x = (static_cast<float>(i) + from + loose * unitOf(h) + shift) * gap;
            const float y = (static_cast<float>(j) + from + loose * unitOf(h >> 16)) * gap;
            if (std::hypot(x - k.x, y - k.y) >= apart || (!out && Piece::rollOf(h, 40) + 1.275f <= own)) continue;
            const float amount = p.amountAt(k.ground, x, y);
            const float least = std::max(out ? 0.48f : kWellIn, 0.5f + (Piece::lateness(h) - 0.5f) * 2 * some);
            if (amount < least || (rank(h, amount) <= own && !(out && amount >= kWellIn))) continue;
            if (-p.coastAt(x, y) >= art.room) return false;
        }
    }
    return true;
}

// A small drawing's own frame: turned, turned over left to right, and scaled. v goes up.
struct Frame {
    float x, y, turn, way, size;
    Vec at(float u, float v) const {
        const float cs = std::cos(turn), sn = std::sin(turn);
        return {x + way * (u * cs - v * sn) * size, y - (u * sn + v * cs) * size};
    }
    Vec from(float px, float py) const {
        const float cs = std::cos(turn), sn = std::sin(turn);
        const float a = (px - x) * way / size, b = (y - py) / size;
        return {a * cs + b * sn, b * cs - a * sn};
    }
};

// How far a place is inside an outline, in pixels.
float insideOf(const std::vector<Vec>& at, float x, float y) {
    float near = 1e9f;
    bool in = false;
    for (std::size_t i = 0, j = at.size() - 1; i < at.size(); j = i++) {
        const Vec a = at[j], b = at[i];
        const float ex = b.x - a.x, ey = b.y - a.y;
        const float t = std::clamp(((x - a.x) * ex + (y - a.y) * ey) / std::max(0.001f, ex * ex + ey * ey), 0.0f, 1.0f);
        const float ox = x - a.x - ex * t, oy = y - a.y - ey * t;
        near = std::min(near, ox * ox + oy * oy);
        if ((a.y > y) != (b.y > y) && x < a.x + ex * (y - a.y) / ey) in = !in;
    }
    return in ? std::sqrt(near) : -std::sqrt(near);
}

// Fills an outline above the waterline. `look` gives the color of a place in it.
constexpr float kNoWater = 1e9f;
void fill(const Piece& p, Canvas& c, const std::vector<Vec>& at, float water, float a,
          const std::function<Rgb(float, float, float)>& look) {
    Vec lo = at[0], hi = at[0];
    for (const Vec& v : at) {
        lo = {std::min(lo.x, v.x), std::min(lo.y, v.y)};
        hi = {std::max(hi.x, v.x), std::max(hi.y, v.y)};
    }
    const int x0 = std::max(p.r_.x, floorOf(lo.x - 1)), x1 = std::min(p.r_.x + p.r_.w, floorOf(hi.x + 1) + 1);
    const int y0 = std::max(p.r_.y, floorOf(lo.y - 1));
    const int y1 = std::min(p.r_.y + p.r_.h, floorOf(std::min(hi.y, water) + 1) + 1);
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x) {
            const float px = static_cast<float>(x) + 0.5f, py = static_cast<float>(y) + 0.5f;
            const float in = insideOf(at, px, py);
            const float cover = std::clamp(in + 0.5f, 0.0f, 1.0f) * std::clamp(water - py + 0.5f, 0.0f, 1.0f);
            if (cover > 0) c.blend(x - p.r_.x, y - p.r_.y, packed(look(px, py, in)), a * cover);
        }
}

// Painted things: one color, `light` for each place, and the thin dark edge.
void solid(const Piece& p, Canvas& c, const std::vector<Vec>& at, float water, std::uint32_t color,
           const std::function<float(float, float)>& light) {
    fill(p, c, at, water, 1, [&](float x, float y, float in) {
        return lit(rgb(color), Piece::kEdgeLight +
                                   (std::clamp(light(x, y), 0.3f, 1.4f) - Piece::kEdgeLight) * ramp(0.2f, 1.3f, in));
    });
}

// A line that ends at the waterline.
void lineAbove(const Piece& p, Canvas& c, Vec a, Vec b, float water, float width, std::uint32_t color, float alpha) {
    if (a.y > b.y) std::swap(a, b);
    if (a.y >= water) return;
    if (b.y > water) b = {a.x + (b.x - a.x) * (water - a.y) / (b.y - a.y), water};
    p.line(c, a.x, a.y, b.x, b.y, width, color, alpha);
}

// A spar or bone: with a dark edge when painted, two pen lines or one in ink.
void spar(const Piece& p, Canvas& c, Vec a, Vec b, float water, float width, std::uint32_t color) {
    if (inked(p)) {
        lineAbove(p, c, a, b, water, 1.25f, kInk, 0.9f);
        return;
    }
    lineAbove(p, c, a, b, water, width + 1.4f, shade(color, 0.36), 0.95f);
    lineAbove(p, c, {a.x - 0.2f, a.y - 0.2f}, {b.x - 0.2f, b.y - 0.2f}, water, width, color, 1);
}

void penPath(const Piece& p, Canvas& c, const std::vector<Vec>& at, float water, float a, bool closed) {
    if (!closed && water == kNoWater) { // a light line in one piece, or it would show dots where its parts meet
        Vec lo = at[0], hi = at[0];
        for (const Vec& v : at) {
            lo = {std::min(lo.x, v.x), std::min(lo.y, v.y)};
            hi = {std::max(hi.x, v.x), std::max(hi.y, v.y)};
        }
        p.shape(c, lo.x - 2, lo.y - 2, hi.x + 2, hi.y + 2, kInk, [&](float x, float y) {
            float near = 9;
            for (std::size_t i = 1; i < at.size(); ++i) {
                const float ex = at[i].x - at[i - 1].x, ey = at[i].y - at[i - 1].y;
                const float dx = x - at[i - 1].x, dy = y - at[i - 1].y;
                const float t = std::clamp((dx * ex + dy * ey) / std::max(0.001f, ex * ex + ey * ey), 0.0f, 1.0f);
                near = std::min(near, std::hypot(dx - ex * t, dy - ey * t));
            }
            return a * std::clamp(1.12f - near, 0.0f, 1.0f);
        });
        return;
    }
    for (std::size_t i = closed ? 0 : 1; i < at.size(); ++i)
        lineAbove(p, c, at[i ? i - 1 : at.size() - 1], at[i], water, 1.25f, kInk, a);
}

// An outline in ink on a little paper.
void drawn(const Piece& p, Canvas& c, const std::vector<Vec>& at, float water, std::uint32_t paper) {
    fill(p, c, at, water, 1, [&](float, float, float) { return rgb(paper); });
    penPath(p, c, at, water, 0.9f, true);
}

// Foam where something stands in the water: a pale torn line close round it, the far half drawn before it and the near
// half after, and a short stretch of a second one farther out.
void foam(const Piece& p, Canvas& c, float x, float y, float rx, float ry, bool front, std::uint32_t h,
          std::uint32_t color = 0xd3e0d8) {
    for (int ring = 0; ring < 2; ++ring) {
        const float far = static_cast<float>(ring), ax = rx + 0.8f + 4.5f * far, ay = ry + 0.4f + 2.2f * far;
        const auto salt = h + 50 + static_cast<std::uint32_t>(ring);
        p.shape(
            c, x - ax - 2, front ? y : y - ay - 2, x + ax + 2, front ? y + ay + 2 : y, color, [&](float px, float py) {
                if ((py >= y) != front) return 0.0f;
                const float ex = (px - x) / ax, ey = (py - y) / ay, e = std::sqrt(ex * ex + ey * ey) + 0.001f;
                const float gx = ex / ax, gy = ey / ay;
                const float off = std::abs(e - 1) * e / std::max(0.001f, std::sqrt(gx * gx + gy * gy));
                const float torn = noise(salt, 9 + ex / e * 3.1f, 9 + ey / e * 2.3f);
                const float wide = 1.6f * ramp(0.26f + 0.34f * far, 0.7f + 0.2f * far, torn); // runs thin, then ends
                return (0.85f - 0.4f * far) * ramp(0.2f, 0.6f, wide) * std::clamp(wide * 0.6f + 0.5f - off, 0.0f, 1.0f);
            });
    }
}

// A soft-edged ribbon with its own width at each point: something under water, or a wisp over it.
struct Bend {
    float x, y, w;
};
void ribbon(const Piece& p, Canvas& c, const std::vector<Bend>& at, std::uint32_t color, float a, float soft) {
    Vec lo{1e9f, 1e9f}, hi{-1e9f, -1e9f};
    for (const Bend& b : at) {
        lo = {std::min(lo.x, b.x - b.w), std::min(lo.y, b.y - b.w)};
        hi = {std::max(hi.x, b.x + b.w), std::max(hi.y, b.y + b.w)};
    }
    p.shape(c, lo.x - soft, lo.y - soft, hi.x + soft, hi.y + soft, color, [&](float px, float py) {
        float in = -99;
        for (std::size_t i = 1; i < at.size(); ++i) {
            const Bend &s = at[i - 1], &e = at[i];
            const float ex = e.x - s.x, ey = e.y - s.y;
            const float t =
                std::clamp(((px - s.x) * ex + (py - s.y) * ey) / std::max(0.001f, ex * ex + ey * ey), 0.0f, 1.0f);
            in = std::max(in, s.w + (e.w - s.w) * t - std::hypot(px - s.x - ex * t, py - s.y - ey * t));
        }
        return a * ramp(-soft * 0.5f, soft * 0.5f, in);
    });
}

// Steam: puffs that swell as they rise and drift off, drawn as one pale shape, lit from the left and thinner on top.
void steam(const Piece& p, Canvas& c, float x, float y, float height, float wide, float a, std::uint32_t h) {
    struct Puff {
        float x, y, r;
    };
    std::array<Puff, 9> puffs;
    for (std::size_t i = 0; i < puffs.size(); ++i) {
        const float t = static_cast<float>(i) / 8, up = t * height;
        const float sway = (noise(h + 31, t * 3.0f, 6) - 0.5f) * wide * 2.6f * std::min(1.0f, t * 2);
        const float grow = 0.30f + 0.85f * std::sin(std::min(1.0f, t * 1.15f) * 2.3f);
        puffs[i] = {x + sway + 0.45f * up * t, y - up,
                    wide * grow * (0.8f + 0.4f * Piece::rollOf(h, 60 + static_cast<int>(i)))};
    }
    p.shaded(c, x - wide * 3, y - height - wide * 1.5f, x + height * 0.45f + wide * 3, y + wide, 0xd3dbd6,
             [&](float px, float py) {
                 float in = -9, light = 1;
                 for (const Puff& q : puffs) {
                     const float dx = px - q.x, dy = py - q.y, d = std::sqrt(dx * dx + dy * dy);
                     if (q.r - d <= in) continue;
                     in = q.r - d;
                     light = 1.02f - 0.13f * (dx * 0.6f + dy * 0.8f) / q.r;
                 }
                 const float up = std::clamp((y - py) / height, 0.0f, 1.0f);
                 return std::pair{a * ramp(-0.3f, 2.2f, in) * (1 - 0.65f * up), light};
             });
}

// Low waves in pen: a few short lines on the water.
void penWaves(const Piece& p, Canvas& c, float x, float y, float half, std::uint32_t h, float a) {
    for (int i = 0; i < 3; ++i) {
        const float f = static_cast<float>(i),
                    len = half * (0.9f - 0.24f * f) * (0.8f + 0.4f * Piece::rollOf(h, 90 + i));
        const float mid = x + (Piece::rollOf(h, 94 + i) - 0.5f) * half * 0.7f;
        p.line(c, mid - len, y + 2.6f * f, mid + len, y + 2.6f * f, 1.1f, kInk, a - 0.15f * f);
    }
}

// Noise turned a little, so that nothing follows the picture's sides.
float turned(std::uint32_t seed, float x, float y, float wide, float high) {
    return noise(seed, (x * 0.89f + y * 0.45f) / wide, (y * 0.89f - x * 0.45f) / high);
}

// A slope drawn in steps, each with a clear edge: 0 at `v` = 0, 1 from the last step on.
float steps(float v, float first, float second, float third, float edge) {
    return 0.24f * ramp(first, first + edge, v) + 0.36f * ramp(second, second + edge, v) +
           0.40f * ramp(third, third + edge, v);
}

// How far the open sea has turned into a terrain's own water, by the terrain's amount.
float waterOver(float amount) {
    return 0.35f * ramp(0.0f, 0.8f, amount) + 0.65f * steps(amount, 0.14f, 0.34f, 0.56f, 0.07f);
}

// Light on the bottom: soft winding streaks that meet and part, over the ground and over what lies on it.
float netAt(std::uint32_t seed, float x, float y) {
    const float sway = noise(seed + 301, x / 21, y / 17) * 22;
    const float one = std::abs(noise(seed + 302, (x + sway) / 21, (y - sway * 0.6f) / 9) - 0.5f);
    const float two = std::abs(noise(seed + 303, (x - sway) / 16, (y + sway * 0.7f) / 12) - 0.5f);
    return std::max(ramp(0.09f, 0, one), 0.8f * ramp(0.08f, 0, two));
}

// Fills an outline under water: soft edges, and the light net over it.
void sunk(const Piece& p, Canvas& c, const std::vector<Vec>& at, float a, float soft, float net,
          const std::function<Rgb(float, float, float)>& look) {
    Vec lo = at[0], hi = at[0];
    for (const Vec& v : at) {
        lo = {std::min(lo.x, v.x), std::min(lo.y, v.y)};
        hi = {std::max(hi.x, v.x), std::max(hi.y, v.y)};
    }
    const int x0 = std::max(p.r_.x, floorOf(lo.x - soft)), x1 = std::min(p.r_.x + p.r_.w, floorOf(hi.x + soft) + 1);
    const int y0 = std::max(p.r_.y, floorOf(lo.y - soft)), y1 = std::min(p.r_.y + p.r_.h, floorOf(hi.y + soft) + 1);
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x) {
            const float px = static_cast<float>(x) + 0.5f, py = static_cast<float>(y) + 0.5f;
            const float in = insideOf(at, px, py), cover = a * ramp(-soft, soft, in);
            if (cover <= 0.004f) continue;
            const Rgb color = look(px, py, in);
            c.blend(x - p.r_.x, y - p.r_.y, packed(net > 0 ? lit(color, 1 + net * netAt(p.m_.seed, px, py)) : color),
                    cover);
        }
}

// Against the open sea these terrains don't end: the water itself changes color with `amount`, so there they win and
// their ground does the fading. Against other sea terrains they share as usual.
float waterBorder(const Piece& p, float amount, float w, float x, float y) {
    if (amount >= 0.99f) return w;
    float all = 0, others = 0;
    const float wx = x + p.wander(71, x, y), wy = y + p.wander(81, x, y);
    for (const int g : p.seaHere_) {
        const auto& near = p.near_[static_cast<std::size_t>(g)];
        if (near.empty()) continue;
        const float here = p.around(near, wx, wy);
        all += here;
        if (g < static_cast<int>(Ground::ShipGraveyard)) others += here;
    }
    return amount + 2.6f * ramp(0, 0.4f, 1 - all) * ramp(0.35f, 0, others) * ramp(0, 0.2f, amount);
}

// ---- Ship graveyard

constexpr std::uint32_t kHull = 0x8b7e6a, kSpar = 0x76644e, kSail = 0xc0b8a0, kPaper = 0xdccfa6;

constexpr std::uint32_t kMurk = 0x3c6063;

// Murky water over silt that lies in low banks.
Rgb shipGraveyardGround(const Spot& s) {
    Rgb water = mix(rgb(0x385a5e), rgb(0x466c6c), ramp(0.25f, 0.75f, s.broad));
    const float sway = noise(s.seed + 304, s.x / 52, s.y / 52) * 40;
    const float silt = turned(s.seed + 306, s.x + sway, s.y - sway, 66, 30) - 0.35f * ramp(0.9f, 0.4f, s.amount);
    water = mix(water, rgb(0x5d8079), 0.55f * ramp(0.50f, 0.54f, silt) + 0.35f * ramp(0.66f, 0.70f, silt));
    water = mix(water, rgb(0x2a474d), 0.5f * ramp(0.30f, 0.26f, silt) * ramp(0.7f, 0.9f, s.amount));
    water = mix(water, rgb(0xa9c8b8), 0.10f * netAt(s.seed, s.x, s.y));
    return mix(s.under, lit(water, 1 + s.fine * 0.03f), waterOver(s.amount));
}

// A ship's side by its place along it, u from the stern (-1) to the bow (1): its rail, higher on the stern and rising
// to the bow, and its bottom.
constexpr float kLong = 20;
float railAt(float u) { return 6.2f + 4.6f * std::pow(std::max(0.0f, u), 2.2f) + (u < -0.5f ? 4.4f : 0.0f); }
float keelAt(float u) {
    const float bow = std::max(0.0f, (u - 0.45f) / 0.55f);
    return -8 + (railAt(1) + 7.5f) * std::pow(bow, 2.4f);
}

// The hull from `from` on to the bow or, with `stern`, from the stern to `from`. It ends broken there.
std::vector<Vec> hullOutline(const Frame& f, float from, bool stern, std::uint32_t h) {
    constexpr int kSteps = 12;
    const float a = stern ? -1.0f : from, b = stern ? from : 1.0f;
    std::vector<Vec> out;
    const auto along = [&](int i) { return a + (b - a) * static_cast<float>(i) / kSteps; };
    for (int i = 0; i <= kSteps; ++i) {
        const float u = along(i);
        if (u > -0.5f && i > 0 && along(i - 1) < -0.5f) { // the step down from the stern deck
            out.push_back(f.at(-0.5f * kLong, railAt(-0.51f)));
            out.push_back(f.at(-0.5f * kLong, railAt(-0.49f)));
        }
        out.push_back(f.at(u * kLong - (u <= -1 ? 1.5f : 0.0f), railAt(u)));
    }
    const auto broken = [&](float u, bool down) {
        for (int i = 1; i < 6; ++i) {
            const float t = static_cast<float>(down ? i : 6 - i) / 6;
            const float jag = (i & 1 ? 2.6f : -1.8f) * (0.6f + 0.8f * Piece::rollOf(h, 20 + i));
            out.push_back(f.at(u * kLong + jag, railAt(u) + (keelAt(u) - railAt(u)) * t));
        }
    };
    if (stern && from < 1) broken(from, true);
    for (int i = kSteps; i >= 0; --i) {
        const float u = along(i);
        out.push_back(f.at(u * kLong + (u <= -1 ? 2.0f : 0.0f), keelAt(u)));
    }
    if (!stern && from > -1) broken(from, false);
    return out;
}

// A ship's side with its planks, and what shows of it under water.
void hull(const Piece& p, Canvas& c, const Frame& f, float water, float from, bool stern, std::uint32_t h) {
    const std::vector<Vec> side = hullOutline(f, from, stern, h);
    // The far rail, over the near one.
    std::vector<Vec> far;
    const float a = stern ? -0.48f : std::max(from, -0.48f), b = stern ? from : 0.97f;
    for (int i = 0; i <= 8; ++i) {
        const float t = static_cast<float>(i) / 8, u = a + (b - a) * t;
        far.push_back(
            f.at(u * kLong, railAt(u) + 0.6f + 2.6f * std::sqrt(std::max(0.0f, 1 - std::pow(2 * t - 1, 4.0f)))));
    }
    far.push_back(f.at(b * kLong, railAt(b) - 1));
    far.push_back(f.at(a * kLong, railAt(a) - 1));
    if (inked(p)) {
        drawn(p, c, far, water, 0xb7a884);
        drawn(p, c, side, water, kPaper);
        for (int i = 1; i <= 3; ++i) { // planks
            const float lo = (stern ? -0.95f : from + 0.1f),
                        hi = (stern ? from - 0.1f : 0.9f - 0.12f * static_cast<float>(i));
            Vec last = f.at(lo * kLong, railAt(lo) - 3.0f * static_cast<float>(i));
            for (int n = 1; n <= 6; ++n) {
                const float u = lo + (hi - lo) * static_cast<float>(n) / 6;
                const Vec next =
                    f.at(u * kLong, (u < -0.5f ? railAt(u) - 4.4f : railAt(u)) - 3.0f * static_cast<float>(i));
                if (n > 1 || lo > -0.5f) lineAbove(p, c, last, next, water - 1, 1, kInk, 0.5f);
                last = next;
            }
        }
        return;
    }
    fill(p, c, far, water, 1,
         [&](float, float, float in) { return lit(rgb(0x54463a), 0.5f + 0.5f * ramp(0, 1.2f, in)); });
    solid(p, c, side, water, kHull, [&](float x, float y) {
        const Vec at = f.from(x, y);
        const float u = std::clamp(at.x / kLong, -1.0f, 1.0f), down = railAt(u) - at.y;
        const float plank = down / 2.7f, seam = (0.5f - std::abs(plank - std::floor(plank) - 0.5f)) * 2.7f;
        const float board = unitOf(hashOf(h, floorOf(plank), floorOf(at.x / 7 + 0.5f * std::floor(plank)))) - 0.5f;
        const float rail = down < 1.6f ? 0.18f : 0.0f;
        const float curve = 0.20f * ramp(0, 9, down) + 0.26f * ramp(0.35f, 1.0f, f.way * u);
        return 1.10f + rail - curve + board * 0.12f - 0.24f * ramp(0.95f, 0.1f, seam);
    });
    p.shape(c, f.x - 30 * f.size, water - 4, f.x + 30 * f.size, water, 0x3a4633, [&](float x, float y) { // weed and wet
        return 0.6f * ramp(4, 0.5f, water - y + 2 * (noise(h + 6, x / 2, 0) - 0.5f)) *
               std::clamp(insideOf(side, x, y) + 0.5f, 0.0f, 1.0f);
    });
}

// What's under water of an outline: darker water that fades with depth.
void drowned(const Piece& p, Canvas& c, const std::vector<Vec>& at, float water, std::uint32_t color, float a,
             float deep) {
    float x0 = 1e9f, x1 = -1e9f;
    for (const Vec& v : at) {
        x0 = std::min(x0, v.x);
        x1 = std::max(x1, v.x);
    }
    p.shape(c, x0 - 2, water - 1, x1 + 2, water + deep, color,
            [&](float x, float y) { return a * ramp(-1.5f, 2, insideOf(at, x, y)) * ramp(deep, 0, y - water); });
}

// Bare ribs where the planks are gone: bent like horns, thin at their tips, lower the farther they are from the hull.
void ribs(const Piece& p, Canvas& c, const Frame& f, float water, float from, float to, int count, std::uint32_t h) {
    for (int i = 0; i < count; ++i) {
        const float t = (static_cast<float>(i) + 0.5f) / static_cast<float>(count),
                    x = (from + (to - from) * t) * kLong;
        const float high = (5.5f + 7 * t) * (0.8f + 0.4f * Piece::rollOf(h, 30 + i)) - x * std::sin(f.turn);
        constexpr int kParts = 5;
        const auto at = [&](int n) {
            const float v = static_cast<float>(n) / kParts;
            return f.at(x - 6 * std::sin(v * kPi * 0.85f) + 2.5f * v, -6 + (high + 6) * v);
        };
        for (int pass = inked(p) ? 1 : 0; pass < 2; ++pass) // the dark edge of the whole rib, then its wood
            for (int n = 1; n <= kParts; ++n) {
                const float wide = 2.3f - 1.3f * static_cast<float>(n) / kParts;
                if (inked(p))
                    lineAbove(p, c, at(n - 1), at(n), water, 1.25f, kInk, 0.9f);
                else
                    lineAbove(p, c, at(n - 1), at(n), water, pass ? wide : wide + 1.4f, pass ? 0x978870 : 0x33291f, 1);
            }
    }
}

// A mast with a broken yard or two and what the wind left of its sail. `up`: its own turn; `sail`: 0 for none.
void mast(const Piece& p, Canvas& c, Vec foot, float up, float way, float high, float sail, float water,
          std::uint32_t h) {
    const Frame f{foot.x, foot.y, up, way, 1};
    const auto r = [&](int n) { return Piece::rollOf(h, n); };
    const float yard = high * 0.72f, slant = (r(41) < 0.5f ? -1.0f : 1.0f) * (0.12f + 0.3f * r(42));
    const float left = high * (0.40f - 0.18f * ramp(0.6f, 0.7f, r(43))),
                right = high * (0.40f - 0.2f * ramp(0.4f, 0.3f, r(43)));
    const auto on = [&](float u, float at) { return f.at(u, at + u * slant); }; // along the yard
    spar(p, c, foot, f.at(0, high), water, 1.7f, kSpar);
    const float upper = high * 0.17f; // the short yard above
    spar(p, c, {f.at(-upper, high * 0.93f + upper * slant)}, {f.at(upper, high * 0.93f - upper * slant)}, water, 1.0f,
         kSpar);
    if (sail > 0) { // hangs from the yard, long on one side and in rags on the other
        const float drop = high * (0.44f + 0.14f * sail), full = r(44) < 0.5f ? -1.0f : 1.0f;
        std::vector<Vec> cloth{on(-left, yard), on(right, yard)};
        constexpr int kTears = 8;
        for (int i = 0; i <= kTears; ++i) {
            const float t = 1 - static_cast<float>(i) / kTears, u = -left + (left + right) * t;
            const float side = 0.5f + 0.5f * full * (2 * t - 1); // 1 where it's whole
            const float torn = (0.30f + 0.75f * side) * (i & 1 ? 0.55f + 0.3f * r(50 + i) : 1.0f);
            cloth.push_back(on(u * (1 - 0.12f * side), yard - drop * torn));
        }
        if (inked(p)) {
            drawn(p, c, cloth, water, 0xe6dab4);
        } else {
            solid(p, c, cloth, water, kSail, [&](float x, float y) {
                const Vec at = f.from(x, y);
                const float fold = noise(h + 3, at.x / 2.2f, at.y / 14) - 0.5f;
                return 1.06f - 0.26f * ramp(-0.5f, 1, f.way * at.x / left) + fold * 0.32f;
            });
        }
    }
    spar(p, c, on(-left, yard), on(right, yard), water, 1.3f, kSpar);
    if (!inked(p)) lineAbove(p, c, f.at(0, yard), f.at(0, high), water, 1.4f, kSpar, 1);
}

void rope(const Piece& p, Canvas& c, Vec a, Vec b, float water, float sag) {
    const Vec mid{(a.x + b.x) / 2, (a.y + b.y) / 2 + sag};
    const std::uint32_t color = inked(p) ? kInk : 0x2e2a22;
    const float w = inked(p) ? 0.9f : 0.7f, alpha = inked(p) ? 0.6f : 0.7f;
    lineAbove(p, c, a, mid, water, w, color, alpha);
    lineAbove(p, c, mid, b, water, w, color, alpha);
}

void wreck(const Piece& p, Canvas& c, const Mark& k) {
    const bool ink = inked(p);
    const float kind = roll(k, 1), a = roll(k, 2), b = roll(k, 3), way = roll(k, 4) < 0.5f ? -1.0f : 1.0f;
    const float s = k.size * (ink ? 0.82f + 0.12f * a : 0.98f + 0.24f * a), water = k.y;
    Frame f{k.x, k.y + 1, 0, way, s};
    float from = -1, half = kLong * s;
    bool stern = false;
    if (kind < 0.40f) { // whole, down by the stern or by the bow
        f.turn = b < 0.5f ? 0.16f + 0.16f * a : -0.12f - 0.14f * a;
        half *= 0.92f;
    } else if (kind < 0.70f) { // broken in two, only ribs left of the stern half
        f.turn = 0.02f + 0.10f * b;
        from = -0.05f;
    } else if (kind < 0.86f) { // the bow stands up out of the water
        f.turn = 0.85f + 0.25f * b;
        f.x -= way * 5 * s;
        from = -0.55f;
        half *= 0.52f;
    } else { // the stern does
        f.turn = -0.55f - 0.25f * b;
        f.x += way * 5 * s;
        from = 0.4f;
        stern = true;
        half *= 0.62f;
    }
    const float mid = kind < 0.70f ? k.x : k.x + way * (kind < 0.86f ? 1.0f : -1.0f) * 1.5f * s;
    if (!ink) {
        drowned(p, c, hullOutline(f, from, stern, k.h), water, 0x1a2a2a, 0.55f, 13 * s);
        foam(p, c, mid, water, half, 3.4f * s, false, k.h);
    }
    if (kind < 0.70f) { // masts, the sail toward the viewer
        const bool two = kind < 0.40f;
        const Vec main = f.at(two ? -1 : 5, 7), fore = f.at(11, 8);
        const float high = (ink ? 21.0f : 23.0f) * s, lean = f.turn + (roll(k, 5) - 0.5f) * 0.3f;
        const Frame up{main.x, main.y, lean, way, 1};
        const Vec top = up.at(0, high);
        rope(p, c, top, f.at(kLong - 1, 10), water, 1.5f);
        if (two) rope(p, c, top, f.at(-kLong + 1, 10), water, 1.5f);
        if (two)
            mast(p, c, fore, lean + 0.12f, way, high * 0.72f, roll(k, 6) < 0.6f ? roll(k, 7) : 0.0f, water, k.h + 9);
        mast(p, c, main, lean, way, high, two || b > 0.4f ? 0.2f + roll(k, 8) : 0.0f, water, k.h + 5);
        if (two && f.turn > 0) spar(p, c, f.at(-13, 9), f.at(-14, 16 + 4 * b), water, 1.4f, kSpar); // a broken one
    }
    if (kind >= 0.70f) { // it leans out from the deck
        const Vec foot = f.at(stern ? 0.0f : 7.0f, 6);
        const float lean = f.turn * 0.95f, high = 17 * s;
        const Vec top = Frame{foot.x, foot.y, lean, way, 1}.at(0, high);
        rope(p, c, top, f.at(stern ? -kLong + 1 : kLong - 1, 10), water, 1);
        mast(p, c, foot, lean, way, high, roll(k, 8) < 0.6f ? 0.3f : 0.0f, water, k.h + 5);
    }
    if (kind >= 0.40f && kind < 0.70f) ribs(p, c, f, water, -0.95f, 0.0f, 4, k.h);
    if (!stern) spar(p, c, f.at(kLong * 0.9f, railAt(0.9f)), f.at(kLong + 8, railAt(1) + 3.5f), water, 1.4f, kSpar);
    hull(p, c, f, water, from, stern, k.h);
    if (stern || (kind < 0.40f && f.turn < 0)) // the stern's windows
        for (int i = 0; i < 3; ++i) {
            const Vec w = f.at(-kLong + 2.6f + 2.7f * static_cast<float>(i), railAt(-1) - 3.4f);
            p.oval(c, w.x, w.y, 0.9f, 1.1f, ink ? kInk : 0x231c16, 0.85f);
        }
    if (kind < 0.86f && b > (ink ? 0.65f : 0.25f)) { // stove in: a hole with ribs behind
        const float u = kind < 0.70f ? 0.12f + 0.3f * a : 0.2f, r = 3.2f + 1.6f * b;
        std::vector<Vec> hole;
        for (int i = 0; i < 9; ++i) {
            const float t = 2 * kPi * static_cast<float>(i) / 9,
                        far = (i & 1 ? 0.75f : 1.1f) * (0.8f + 0.4f * roll(k, 60 + i));
            hole.push_back(f.at(u * kLong + std::cos(t) * r * 1.25f * far, 2.2f + std::sin(t) * r * 0.72f * far));
        }
        if (ink) {
            drawn(p, c, hole, water, 0xa89873);
        } else {
            fill(p, c, hole, water, 0.92f, [](float, float, float) { return rgb(0x261f1a); });
        }
        for (int i = -1; i <= 1; i += 2) {
            const float x = u * kLong + 1.4f * static_cast<float>(i);
            lineAbove(p, c, f.at(x, 2.2f - r * 0.55f), f.at(x, 2.2f + r * 0.55f), water, 1, ink ? kInk : 0x6d5d49,
                      0.8f);
        }
    }
    if (ink)
        penWaves(p, c, mid, water + 0.5f, half * 1.15f, k.h, 0.8f);
    else
        foam(p, c, mid, water, half, 3.4f * s, true, k.h);
}

// A mast alone, standing up from a ship that went down under it.
void loneMast(const Piece& p, Canvas& c, const Mark& k) {
    const float s = k.size, a = roll(k, 2), way = roll(k, 4) < 0.5f ? -1.0f : 1.0f;
    const float lean = -0.12f - 0.28f * a, high = (inked(p) ? 19.0f + 4 * a : 21.0f + 7 * a) * s;
    if (!inked(p)) {
        foam(p, c, k.x, k.y, 3.5f, 1.6f, false, k.h);
    }
    const Frame f{k.x, k.y, lean, way, 1};
    rope(p, c, f.at(0, high * 0.95f), {k.x - way * 9 * s, k.y}, k.y, 1);
    mast(p, c, {k.x, k.y}, lean, way, high, roll(k, 8) < 0.75f ? 0.3f + a * 0.6f : 0.0f, k.y, k.h);
    if (inked(p)) {
        penWaves(p, c, k.x, k.y, 6 * s, k.h, 0.7f);
        return;
    }
    if (a > 0.5f) { // the crow's nest
        const std::vector<Vec> nest{f.at(-2.6f, high * 0.96f), f.at(2.6f, high * 0.96f), f.at(1.8f, high * 0.86f),
                                    f.at(-1.8f, high * 0.86f)};
        solid(p, c, nest, k.y, kHull, [](float, float) { return 1.0f; });
    }
    foam(p, c, k.x, k.y, 3.5f, 1.6f, true, k.h);
}

// A ship on the bottom, seen from above through the water: whole, broken in two, or only its keel and ribs left.
void sunken(const Piece& p, Canvas& c, const Mark& k) {
    const float s = k.size * (0.95f + 0.4f * roll(k, 6)), sort = roll(k, 9);
    const float way = roll(k, 4) < 0.5f ? -1.0f : 1.0f, turn = (roll(k, 5) - 0.5f) * 1.5f;
    const Frame whole{k.x, k.y, turn, way, s};
    const Rgb wood = mix(rgb(kHull), rgb(kMurk), 0.62f), dark = rgb(0x213c42);
    // Half the ship's width at a place along it.
    const auto beam = [](float u) {
        return u > 0 ? 5.6f * std::sqrt(std::max(0.0f, 1 - std::pow(u / 21, 2.2f)))
                     : 5.6f - 1.6f * std::pow(u / 19, 2.0f);
    };
    const auto part = [&](const Frame& f, float from, float to) {
        std::vector<Vec> deck, shade;
        constexpr int kSteps = 12;
        for (int side = 0; side < 2; ++side)
            for (int i = 0; i <= kSteps; ++i) {
                const float t = static_cast<float>(side ? kSteps - i : i) / kSteps, u = from + (to - from) * t;
                const float jag = (from > -19 && t == 0) || (to < 21 && t == 1) ? (side ? 2.5f : -2.0f) : 0.0f;
                deck.push_back(f.at(u + jag, side ? -beam(u) : beam(u)));
            }
        if (from > -19) deck.push_back(f.at(from + 3.5f, -1)); // splintered where it broke
        for (const Vec& v : deck) shade.push_back({v.x + 2.2f * s, v.y + 2.6f * s});
        sunk(p, c, shade, 0.55f, 2.2f, 0, [&](float, float, float) { return dark; });
        sunk(p, c, deck, 0.92f, 0.8f, 0.2f, [&](float x, float y, float in) {
            const Vec at = f.from(x, y);
            const float seam = (0.5f - std::abs(at.y / 2.7f - std::floor(at.y / 2.7f) - 0.5f)) * 2.7f;
            const float rim = ramp(1.9f, 1.1f, in), hold = std::max(std::abs(at.x + 2) - 3.4f, std::abs(at.y) - 2.0f);
            const float gone = turned(k.h + 4, at.x, at.y, 5, 3); // planks missing, the beams below to be seen
            const float ribs = std::abs(at.x / 4.0f - std::floor(at.x / 4.0f) - 0.5f);
            Rgb color = lit(wood, 0.92f + 0.28f * rim - 0.2f * ramp(1.0f, 0.1f, seam) - 0.02f * at.y);
            const float open =
                std::max(ramp(0.4f, -0.4f, hold), ramp(0.60f, 0.66f, gone) * (0.5f + ramp(0.2f, 0.3f, ribs)) * 0.7f);
            return mix(color, dark, std::min(0.85f, open) * (1 - rim));
        });
    };
    const auto pole = [&](Vec a, Vec b, float wide) { // a mast lying where it fell
        ribbon(p, c, {{a.x + 1.5f, a.y + 1.8f, wide}, {b.x + 1.5f, b.y + 1.8f, wide * 0.7f}}, packed(dark), 0.5f, 1.5f);
        ribbon(p, c, {{a.x, a.y, wide}, {b.x, b.y, wide * 0.6f}}, packed(lit(wood, 1.12f)), 0.9f, 1.0f);
    };
    if (sort < 0.38f) {
        part(whole, -19, 21);
        const Vec foot = whole.at(6, 0), top = whole.at(1, 17);
        pole(foot, top, 0.9f * s);
        pole(whole.at(-2, 10), whole.at(7.5f, 13), 0.6f * s);
    } else if (sort < 0.72f) {
        Frame bow = whole, stern = whole;
        const float bent = roll(k, 10) - 0.5f; // the two halves drifted apart as they sank
        bow.turn += 1.3f * bent;
        stern.turn -= 0.7f * bent;
        const Vec there = whole.at(3 + 6 * roll(k, 11), 8 * bent);
        bow.x = there.x;
        bow.y = there.y;
        part(stern, -19, -2);
        part(bow, 1, 21);
        if (roll(k, 12) < 0.6f) pole(whole.at(-5, -8), whole.at(9 * roll(k, 13), -13), 0.8f * s);
    } else { // ribs in pairs, bent out from the keel, shorter to the ends
        const std::uint32_t bone = packed(lit(wood, 1.1f));
        const Vec a = whole.at(-18, 0), b = whole.at(20, 0);
        for (int pass = 0; pass < 2; ++pass) {
            const float off = pass ? 0.0f : 1.7f * s, strong = pass ? 0.9f : 0.5f;
            const std::uint32_t color = pass ? bone : packed(dark);
            for (int i = 0; i < 9; ++i) {
                const float u = -15 + 3.9f * static_cast<float>(i);
                for (const float side : {-1.0f, 1.0f}) {
                    if (Piece::rollOf(k.h, 60 + 2 * i + (side > 0)) < 0.16f) continue;
                    const float far = beam(u) * 1.25f * (0.75f + 0.35f * Piece::rollOf(k.h, 80 + 2 * i + (side > 0)));
                    const Vec m = whole.at(u + 0.4f, side * far * 0.6f), e = whole.at(u - 1.6f, side * far);
                    const Vec o = whole.at(u, 0);
                    ribbon(p, c,
                           {{o.x + off, o.y + off, 0.7f * s},
                            {m.x + off, m.y + off, 0.6f * s},
                            {e.x + off, e.y + off, 0.35f * s}},
                           color, strong, 1.0f);
                }
            }
            ribbon(p, c, {{a.x + off, a.y + off, 0.8f * s}, {b.x + off, b.y + off, 0.7f * s}}, color, strong, 1.0f);
        }
    }
}

// What floats about: planks, a barrel, a crate's lid.
void flotsam(const Piece& p, Canvas& c, const Mark& k) {
    const bool ink = inked(p);
    const float s = k.size * (ink ? 0.9f : 1.0f);
    const int count = 1 + static_cast<int>(roll(k, 2) * 2.6f);
    for (int i = 0; i < count; ++i) {
        const float x = k.x + (roll(k, 70 + i) - 0.5f) * 17 * std::min(1, i), y = k.y + 3.6f * static_cast<float>(i);
        const float turn = (roll(k, 74 + i) - 0.5f) * 0.9f, len = (3.4f + 3.2f * roll(k, 78 + i)) * s;
        const float ex = std::cos(turn) * len, ey = std::sin(turn) * len * 0.6f;
        if (!ink) p.line(c, x - ex * 0.9f, y - ey + 1.9f, x + ex * 1.2f, y + ey + 1.9f, 0.9f, 0xc9dbd2, 0.55f);
        if (roll(k, 82 + i) < 0.28f) { // a barrel on its side
            const float r = 2.4f * s;
            if (ink) {
                const std::vector<Vec> side{{x - r * 1.5f, y - r * 0.7f},
                                            {x, y - r},
                                            {x + r * 1.5f, y - r * 0.7f},
                                            {x + r * 1.5f, y + r * 0.6f},
                                            {x - r * 1.5f, y + r * 0.6f}};
                drawn(p, c, side, kNoWater, kPaper);
                p.line(c, x - r * 0.5f, y - r * 0.8f, x - r * 0.5f, y + r * 0.5f, 1, kInk, 0.7f);
            } else {
                p.shaded(c, x - r * 1.7f, y - r - 1, x + r * 1.7f, y + r + 1, 0x86694a, [&](float px, float py) {
                    const float u = (px - x) / (r * 1.6f), v = (py - y) / (r * (1 - 0.25f * u * u));
                    const float in = std::min((1 - std::abs(u)) * r * 1.6f, (1 - std::abs(v)) * r);
                    const float hoop = std::abs(std::abs(u) - 0.5f) < 0.13f ? 0.35f : 0.0f;
                    return std::pair{std::clamp(in + 0.5f, 0.0f, 1.0f) * std::clamp(y + r * 0.6f - py, 0.0f, 1.0f),
                                     0.36f + (1.08f - 0.3f * v - hoop - 0.36f) * ramp(0.1f, 1.1f, in)};
                });
            }
        } else {
            spar(p, c, {x - ex, y - ey}, {x + ex, y + ey}, kNoWater, 1.4f * s, 0x9a8a70);
        }
    }
}

constexpr float kWreckApart = 50, kSmallerApart = 35;

void shipGraveyardMark(const Piece& p, Canvas& c, const Mark& k) {
    if (leads(p, k, kShipGraveyard, kWreckApart)) {
        if (roll(k, 0) < 0.82f)
            wreck(p, c, k);
        else
            loneMast(p, c, k);
    } else if (k.size > 0.86f && leads(p, k, kShipGraveyard, kSmallerApart)) {
        if (roll(k, 0) < 0.22f)
            loneMast(p, c, k);
        else
            sunken(p, c, k);
    } else if (k.size > 0.88f && roll(k, 0) < 0.36f) {
        flotsam(p, c, k);
    }
}

void shipGraveyardInk(const Piece& p, Canvas& c, const Mark& k) {
    if (leads(p, k, kShipGraveyard, 48))
        wreck(p, c, k);
    else if (k.size > 0.8f && roll(k, 0) < 0.5f && leads(p, k, kShipGraveyard, 32))
        loneMast(p, c, k);
    else if (k.size > 0.78f && roll(k, 0) < 0.35f)
        flotsam(p, c, k);
}

// ---- Cursed sea

constexpr std::uint32_t kGloom = 0x1c3735;

Rgb cursedSeaGround(const Spot& s) {
    Rgb water = mix(rgb(0x162d2e), rgb(0x26463f), ramp(0.25f, 0.75f, s.broad));
    const float sway = noise(s.seed + 311, s.x / 60, s.y / 60) * 50; // the bottom falls away in ledges here too
    const float ledge = turned(s.seed + 312, s.x + sway, s.y - sway, 90, 34);
    water = lit(water, 1.12f - 0.13f * ramp(0.42f, 0.46f, ledge) - 0.15f * ramp(0.60f, 0.64f, ledge));
    return mix(s.under, lit(water, 1 + s.fine * 0.03f), waterOver(s.amount));
}

// A wisp of mist on the water: a few thin strands along one bent path, that part, cross and run out at both ends. One
// end may roll up. All wisps near each other lie along the same slow drift of air.
void mistWisp(const Piece& p, Canvas& c, const Mark& k) {
    struct Point {
        float x, y, wide, a;
    };
    constexpr int kHalf = 18, kPoints = 2 * kHalf + 1;
    const float way = roll(k, 4) < 0.5f ? -1.0f : 1.0f, curl = roll(k, 20) < 0.7f ? 0.20f + 0.10f * roll(k, 21) : 0.05f;
    const float side = roll(k, 22) < 0.5f ? -1.0f : 1.0f, step = std::min(2.0f, (1.7f + 0.5f * roll(k, 23)) * k.size);
    std::array<Vec, kPoints> path{};
    std::array<float, kPoints> turns{};
    for (const int dir : {-1, 1}) { // from the middle to each end
        Vec at{k.x, k.y};
        float rolled = 0;
        for (int i = 0; i <= kHalf; ++i) {
            const auto n = static_cast<std::size_t>(kHalf + dir * i);
            const float drift = (noise(p.m_.seed + 315, at.x / 70, at.y / 50) - 0.5f) * 1.9f;
            const float t = static_cast<float>(i) / kHalf;
            if (static_cast<float>(dir) * way > 0) rolled += side * curl * 4.2f * t * t;
            const float turn = drift + rolled * static_cast<float>(dir);
            path[n] = at;
            turns[n] = turn;
            const float far = static_cast<float>(dir) * step * (1 - 0.45f * std::min(1.0f, std::abs(rolled) / 3));
            at = {at.x + std::cos(turn) * far, at.y + std::sin(turn) * far * 0.75f};
        }
    }
    const int strands = 3 + static_cast<int>(2.4f * roll(k, 24));
    std::vector<std::array<Point, kPoints>> all(static_cast<std::size_t>(strands));
    Vec lo{1e9f, 1e9f}, hi{-1e9f, -1e9f};
    for (int j = 0; j < strands; ++j) {
        const float from = j == 0 ? 0.0f : 0.45f * roll(k, 30 + j),
                    to = j == 0 ? 1.0f : 0.95f - 0.35f * roll(k, 40 + j);
        const float off = (static_cast<float>(j) - static_cast<float>(strands - 1) / 2) * 2.6f,
                    phase = 6.28f * roll(k, 50 + j);
        for (int i = 0; i < kPoints; ++i) {
            const auto n = static_cast<std::size_t>(i);
            const float even = static_cast<float>(i) / (kPoints - 1);
            const float t = way > 0 ? even : 1 - even; // 1 where it rolls up
            const float u = std::clamp((t - from) / (to - from), 0.0f, 1.0f);
            const float swell = ramp(0, 0.5f, u) * ramp(1, 0.72f, u); // long at the tail, shorter at the curl
            const float apart = (off * (1.15f - 0.9f * t) + 2.4f * std::sin(phase + 6 * t)) * ramp(1, 0.6f, t) * way;
            const Vec at{path[n].x - std::sin(turns[n]) * apart, path[n].y + std::cos(turns[n]) * apart * 0.8f};
            const float there =
                ramp(0.45f, 0.75f, p.amountAt(k.ground, at.x, at.y)) * ramp(5, 16, -p.coastAt(at.x, at.y));
            const float wide = (0.4f + (j == 0 ? 1.7f : 1.1f) * swell) * k.size * (0.4f + 0.6f * there);
            all[static_cast<std::size_t>(j)][n] = {at.x, at.y, wide,
                                                   (j == 0 ? 0.34f : 0.21f) * std::sqrt(swell) * there};
            lo = {std::min(lo.x, at.x), std::min(lo.y, at.y)};
            hi = {std::max(hi.x, at.x), std::max(hi.y, at.y)};
        }
    }
    p.shape(c, lo.x - 5, lo.y - 5, hi.x + 5, hi.y + 5, 0x9db3a5, [&](float x, float y) {
        float clear = 1; // what the strands leave to be seen of the water
        for (const auto& strand : all) {
            float most = 0;
            for (std::size_t i = 1; i < strand.size(); ++i) {
                const Point &a = strand[i - 1], &b = strand[i];
                const float ex = b.x - a.x, ey = b.y - a.y, dx = x - a.x, dy = y - a.y;
                if (std::abs(dx) > 9 || std::abs(dy) > 9) continue;
                const float t = std::clamp((dx * ex + dy * ey) / std::max(0.001f, ex * ex + ey * ey), 0.0f, 1.0f);
                const float off = std::hypot(dx - ex * t, dy - ey * t), soft = a.wide + (b.wide - a.wide) * t + 1.3f;
                most = std::max(most, (a.a + (b.a - a.a) * t) * ramp(soft, 0, off));
            }
            clear *= 1 - most;
        }
        return std::min(0.42f, 1 - clear);
    });
}

// Something long and pale winding by below: a blunt head, a ragged fin along its back, a tail that runs out.
void paleShape(const Piece& p, Canvas& c, const Mark& k) {
    const float s = k.size, way = roll(k, 4) < 0.5f ? -1.0f : 1.0f, turn = (roll(k, 5) - 0.5f) * 0.8f;
    const Frame f{k.x, k.y, turn, way, s};
    constexpr int kParts = 26;
    const auto spine = [&](float t) {
        return Vec{26 - 50 * t, std::sin(t * 9.0f + 5 * roll(k, 6)) * (2.0f + 5.0f * t)};
    };
    const auto wide = [](float t) {
        return 2.9f * std::sqrt(std::min(1.0f, t * 8 + 0.12f)) * std::pow(1 - t, 0.7f) + 0.3f;
    };
    std::vector<Vec> body, fin;
    for (int side = 0; side < 2; ++side)
        for (int i = 0; i <= kParts; ++i) {
            const float t = static_cast<float>(side ? kParts - i : i) / kParts;
            const Vec at = spine(t);
            body.push_back(f.at(at.x, at.y + (side ? -wide(t) : wide(t))));
            const float up = side ? 0.0f : wide(t) + (i & 1 ? 3.0f : 1.2f) * ramp(0.05f, 0.2f, t) * (1.2f - t);
            fin.push_back(f.at(at.x - (side ? 0.0f : 1.5f), at.y + up));
        }
    const Rgb pale = mix(rgb(0xa9b8a4), rgb(kGloom), 0.34f), deep = rgb(kGloom);
    sunk(p, c, fin, 0.75f, 0.9f, 0, [&](float, float, float) { return mix(pale, deep, 0.45f); });
    sunk(p, c, body, 0.9f, 0.9f, 0, [&](float x, float y, float in) {
        const float t = std::clamp((26 - f.from(x, y).x) / 50, 0.0f, 1.0f);
        const float back = ramp(0, 2.4f, in);
        return mix(mix(pale, deep, 0.4f - 0.4f * back), deep, 0.75f * ramp(0.35f, 1, t));
    });
    const Vec eye = f.at(23, spine(0.06f).y + 0.7f);
    p.oval(c, eye.x, eye.y, 0.8f, 0.8f, 0x122423, 0.85f);
}

// The drowned, standing in the depths: a few hooded shapes that fade downward.
void drownedOnes(const Piece& p, Canvas& c, const Mark& k) {
    const int count = 3 + static_cast<int>(roll(k, 6) * 2.6f);
    for (int i = 0; i < count; ++i) { // from the back to the front
        const float back = 1 - static_cast<float>(i) / static_cast<float>(count - 1);
        const float s = k.size * (1.1f - 0.4f * back) * (0.92f + 0.2f * roll(k, 20 + i)), way = i & 1 ? 1.0f : -1.0f;
        const float x = k.x + way * (3 + 11 * roll(k, 30 + i) * (0.4f + 0.6f * back)),
                    y = k.y - 9 * back + 5 * roll(k, 40 + i);
        const Frame f{x, y, (roll(k, 50 + i) - 0.5f) * 0.22f, way, s};
        // A bowed hood, sloping shoulders, a long robe in rags at its foot.
        const std::vector<Vec> robe{f.at(1.6f, 22),     f.at(2.5f, 19.4f), f.at(2.7f, 17),  f.at(1.9f, 15),
                                    f.at(3.4f, 12.8f),  f.at(3.8f, 7),     f.at(4.2f, 0),   f.at(2.8f, 2.4f),
                                    f.at(1.8f, -2),     f.at(0.4f, 1.6f),  f.at(-1.5f, -1), f.at(-2.5f, 2.2f),
                                    f.at(-4.0f, -0.6f), f.at(-3.6f, 7),    f.at(-3.1f, 13), f.at(-1.5f, 15.4f),
                                    f.at(-1.5f, 18),    f.at(0, 20.6f)};
        const Rgb pale = mix(rgb(0x9fb1a0), rgb(kGloom), 0.42f + 0.3f * back);
        sunk(p, c, robe, 0.9f, 0.9f, 0, [&](float px, float py, float in) {
            const Vec at = f.from(px, py);
            const float fold = std::abs(std::sin(at.x * 1.5f + 0.6f * std::sin(at.y / 3))),
                        hood = std::hypot((at.x - 1.1f) / 1.2f, (at.y - 17.2f) / 1.8f);
            const float dark = std::max(0.62f * ramp(1.3f, 0.3f, hood), 0.22f * fold * ramp(13, 9, at.y));
            return mix(lit(pale, 1.06f - 0.05f * f.way * at.x + 0.1f * ramp(1.5f, 0.3f, in)), rgb(kGloom),
                       std::max(dark, 0.95f * ramp(12, 0, at.y)));
        });
    }
}

// What is left of a town on the bottom: gabled houses, a broken arch, a wall. They take the water's color, more at
// their feet than at their tops.
void drownedTown(const Piece& p, Canvas& c, const Mark& k) {
    const auto part = [&](const std::vector<Vec>& at, std::uint32_t color, float light, float foot, float high,
                          float back) {
        sunk(p, c, at, 0.95f, 0.7f, 0.12f, [&](float, float y, float in) {
            const float up = std::clamp((foot - y) / high, 0.0f, 1.0f);
            const float course = std::abs(y / 2.4f - std::floor(y / 2.4f) - 0.5f);
            const Rgb own =
                lit(rgb(color), light * (1 + 0.16f * ramp(1.4f, 0.4f, in) - 0.14f * ramp(0.1f, 0.02f, course)));
            return mix(own, rgb(kGloom), 0.36f + 0.22f * back + 0.42f * (1 - up));
        });
    };
    constexpr std::uint32_t kStone = 0x9aa694, kRoof = 0x5f7a77;
    const auto house = [&](float x, float y, float s, float way, float back, std::uint32_t h) {
        const Frame f{x, y, (unitOf(h) - 0.5f) * 0.24f, way, s};
        const float wall = 6.5f + 2.5f * unitOf(h >> 7), roof = 6.5f + 2 * unitOf(h >> 11), high = (wall + roof) * s;
        part({f.at(0, 0), f.at(0, wall), f.at(9.5f, wall), f.at(9.5f, 0)}, kStone, 0.74f, y, high, back);
        part({f.at(-7, 0), f.at(-7, wall), f.at(-3.5f, wall + roof), f.at(0, wall), f.at(0, 0)}, kStone, 1.0f, y, high,
             back);
        const float gone = 5.5f + 4 * unitOf(h >> 3); // the roof has fallen in beyond this
        part({f.at(-3.5f, wall + roof + 0.8f), f.at(gone, wall + roof + 0.4f), f.at(gone - 1.5f, wall + roof * 0.55f),
              f.at(gone + 1.2f, wall + 1), f.at(0.8f, wall - 0.8f)},
             kRoof, 0.95f, y, high, back);
        for (const Vec& w : {Vec{-3.5f, wall * 0.75f}, Vec{3, wall * 0.5f}, Vec{6.8f, wall * 0.5f}}) {
            const Vec at = f.at(w.x, w.y);
            p.oval(c, at.x, at.y, 0.95f * s, 1.5f * s, 0x122423, 0.75f);
        }
    };
    const auto church = [&](float x, float y, float s, float way, float back) { // its front wall, broken off aslant
        const Frame f{x, y, 0.07f * way, way, s};
        part({f.at(-7, 0), f.at(-7, 11), f.at(-5.6f, 14), f.at(-3.2f, 17.6f), f.at(-0.6f, 21.5f), f.at(0.8f, 20.4f),
              f.at(1.6f, 17.6f), f.at(3.0f, 17), f.at(3.6f, 13.2f), f.at(5.4f, 12.4f), f.at(6, 8.6f), f.at(7, 8),
              f.at(7, 0)},
             kStone, 0.95f, y, 20 * s, back);
        const auto window = [&](float mid, float low, float wide, float high) { // pointed, the dark behind it
            sunk(p, c,
                 {f.at(mid - wide, low), f.at(mid - wide, low + high * 0.6f), f.at(mid, low + high),
                  f.at(mid + wide, low + high * 0.6f), f.at(mid + wide, low)},
                 0.8f, 0.6f, 0, [](float, float, float) { return rgb(0x122423); });
        };
        window(-0.6f, 0, 2.1f, 7);
        window(-0.6f, 10, 1.7f, 6);
        window(-4.6f, 4, 0.8f, 5);
        window(3.8f, 4, 0.8f, 5);
    };
    const float way = roll(k, 4) < 0.5f ? -1.0f : 1.0f, s = 0.92f * k.size;
    const std::uint32_t h = k.h;
    if (roll(k, 5) < 0.45f)
        church(k.x + way * 3, k.y - 7, s, way, 0.45f);
    else
        house(k.x + way * 4, k.y - 8, s * 0.8f, -way, 0.9f, hashOf(h, 5, 1));
    if (roll(k, 7) < 0.75f) house(k.x - way * 12, k.y - 2, s * 0.86f, way, 0.4f, hashOf(h, 5, 2));
    house(k.x + way * (7 + 4 * roll(k, 8)), k.y + 4, s, roll(k, 9) < 0.5f ? way : -way, 0, hashOf(h, 5, 3));
}

// The top of a bell tower whose town is long gone.
void bellTower(const Piece& p, Canvas& c, const Mark& k) {
    const bool ink = inked(p);
    const float s = k.size * (ink ? 0.88f : 1.05f), way = roll(k, 4) < 0.5f ? -1.0f : 1.0f, water = k.y;
    const Frame f{k.x, k.y + 1, 0.10f + 0.12f * roll(k, 5), way, s};
    const auto quad = [&](float x0, float x1, float lo, float hi, float in) {
        return std::vector<Vec>{f.at(x0 + in, hi), f.at(x1 - in, hi), f.at(x1, lo), f.at(x0, lo)};
    };
    const auto part = [&](const std::vector<Vec>& at, std::uint32_t color, float fold, bool stone) {
        if (ink) {
            drawn(p, c, at, water, kPaper);
            return;
        }
        solid(p, c, at, water, color, [&](float x, float y) {
            const Vec l = f.from(x, y);
            const int row = floorOf(l.y / 2.6f);
            const float block = unitOf(hashOf(k.h, row, floorOf((l.x + (row & 1 ? 1.6f : 0.0f)) / 3.6f))) - 0.5f;
            const float right = way * l.x > fold ? 0.72f : 1.10f; // two of its sides show
            return right + block * (stone ? 0.24f : 0.10f) - 0.16f * ramp(6, 0, water - y);
        });
    };
    if (!ink) {
        drowned(p, c, quad(-6, 6, -16, 1, 0), water, 0x0e1c1b, 0.6f, 14 * s);
        foam(p, c, k.x, water, 6.5f * s, 2.6f * s, false, k.h, 0x9fb5a8);
    }
    const Vec tip = f.at(0, 31), roof = f.at(0, 27);
    spar(p, c, roof, tip, water, 1.0f, 0x6a6a60);
    part(quad(-5.6f, 5.6f, -2, 17, 0.4f), 0x7e8375, 2.2f, true);
    // The arch, with the bell still in it.
    const std::uint32_t dark = ink ? kInk : 0x141d1b;
    if (ink) {
        std::vector<Vec> arch{f.at(-2.6f, 6.5f)};
        for (int i = 0; i <= 6; ++i) {
            const float t = kPi * static_cast<float>(i) / 6;
            arch.push_back(f.at(-2.6f * std::cos(t), 11.5f + 3 * std::sin(t)));
        }
        arch.push_back(f.at(2.6f, 6.5f));
        drawn(p, c, arch, water, 0xa89873);
    } else {
        const Vec top = f.at(0, 11.5f);
        p.oval(c, top.x, top.y, 2.7f * s, 2.9f * s, dark, 0.95f);
        fill(p, c, quad(-2.7f, 2.7f, 6.5f, 11.5f, 0), water, 0.95f, [&](float, float, float) { return rgb(dark); });
    }
    const std::vector<Vec> bell{f.at(-0.7f, 12.4f), f.at(0.7f, 12.4f), f.at(1.1f, 9.6f),
                                f.at(1.8f, 8.4f),   f.at(-1.8f, 8.4f), f.at(-1.1f, 9.6f)};
    fill(p, c, bell, water, 1, [&](float, float, float) { return rgb(ink ? kInk : 0x8a7a4c); });
    part(quad(-6.6f, 6.6f, 16, 18.2f, 0), 0x8b8f80, 2.6f, false);
    part({f.at(-0.5f, 28), f.at(0.5f, 28), f.at(6.2f, 18), f.at(-6.2f, 18)}, 0x4b5753, 1.0f, false);
    if (ink) {
        for (const float at : {2.6f, 4.0f})
            lineAbove(p, c, f.at(at * way, 1), f.at(at * way, 15), water, 1, kInk, 0.5f);
        penWaves(p, c, k.x, water, 9 * s, k.h, 0.75f);
    } else {
        foam(p, c, k.x, water, 6.5f * s, 2.6f * s, true, k.h, 0x9fb5a8);
    }
}

// Bones of a hand and wrist, reaching up.
void boneHand(const Piece& p, Canvas& c, const Mark& k) {
    const bool ink = inked(p);
    const float s = k.size * (ink ? 1.0f : 1.12f), way = roll(k, 4) < 0.5f ? -1.0f : 1.0f, water = k.y;
    const Frame f{k.x, k.y, (roll(k, 5) - 0.5f) * 0.4f, way, s};
    constexpr std::uint32_t kBone = 0xb9bb9f;
    if (!ink) {
        foam(p, c, k.x, water, 3.6f * s, 1.6f * s, false, k.h, 0x9fb5a8);
    }
    spar(p, c, f.at(-1.3f, -1), f.at(-1.0f, 6), water, 1.3f, kBone);
    spar(p, c, f.at(1.3f, -1), f.at(1.0f, 6), water, 1.3f, kBone);
    const std::vector<Vec> palm{f.at(-2.3f, 6), f.at(-3.2f, 10.5f), f.at(2.9f, 11), f.at(2.2f, 6)};
    if (ink)
        drawn(p, c, palm, water, kPaper);
    else
        solid(p, c, palm, water, kBone, [&](float x, float y) {
            const Vec at = f.from(x, y);
            return 1.02f - 0.28f * ramp(0.2f, 0.45f, std::abs(at.x / 1.9f - std::floor(at.x / 1.9f) - 0.5f));
        });
    struct Finger {
        float x, y, mx, my, ex, ey;
    };
    static constexpr std::array<Finger, 5> kFingers = {{{-2.7f, 10.5f, -4.6f, 14.5f, -4.0f, 18},
                                                        {-0.9f, 11, -1.5f, 16, -0.2f, 20},
                                                        {0.9f, 11, 1.5f, 15.8f, 2.8f, 19.2f},
                                                        {2.6f, 10.5f, 4.4f, 14, 5.8f, 16.6f},
                                                        {2.4f, 7, 6.0f, 8.6f, 7.4f, 11.4f}}};
    for (const Finger& g : kFingers) {
        spar(p, c, f.at(g.x, g.y), f.at(g.mx, g.my), water, 1.2f, kBone);
        spar(p, c, f.at(g.mx, g.my), f.at(g.ex, g.ey), water, 1.0f, kBone);
    }
    if (ink)
        penWaves(p, c, k.x, water, 6 * s, k.h, 0.75f);
    else
        foam(p, c, k.x, water, 3.6f * s, 1.6f * s, true, k.h, 0x9fb5a8);
}

// A dead bough, bent over the water.
void deadBough(const Piece& p, Canvas& c, const Mark& k) {
    const float s = k.size * (0.9f + 0.3f * roll(k, 6)), way = roll(k, 4) < 0.5f ? -1.0f : 1.0f, water = k.y;
    const Frame f{k.x, k.y, 0, way, s};
    constexpr std::uint32_t kWood = 0x5d5a4a;
    if (!inked(p)) {
        foam(p, c, k.x, water, 3.4f * s, 1.5f * s, false, k.h, 0x9fb5a8);
    }
    const auto limb = [&](Vec a, Vec b, Vec e, float w) {
        spar(p, c, f.at(a.x, a.y), f.at(b.x, b.y), water, w, kWood);
        spar(p, c, f.at(b.x, b.y), f.at(e.x, e.y), water, w * 0.65f, kWood);
    };
    // A bent stem, and boughs that leave it to one side and the other, each its own way.
    const float lean = 2 + 6 * roll(k, 7), high = 13 + 7 * roll(k, 8);
    const Vec knee{-1.5f - 2 * roll(k, 9), high * 0.45f}, top{lean, high};
    for (int i = 0; i < 4; ++i) {
        const float t = 0.1f + 0.28f * static_cast<float>(i), side = i & 1 ? 1.0f : -1.0f;
        const Vec from{knee.x + (top.x - knee.x) * t, knee.y + (top.y - knee.y) * t};
        const float len = (5 + 5 * roll(k, 10 + i)) * (1.15f - 0.5f * t), rise = 0.1f + 0.8f * roll(k, 20 + i);
        const Vec mid{from.x + side * len * 0.8f, from.y + len * rise};
        limb(from, mid, {mid.x + side * len * 0.35f * roll(k, 30 + i), mid.y + len * 0.7f}, 1.2f);
        if (roll(k, 40 + i) < 0.6f)
            limb(mid, {mid.x + side * len * 0.4f, mid.y + 0.5f}, {mid.x + side * len * 0.7f, mid.y + len * 0.3f}, 0.8f);
    }
    limb({0, -1}, knee, top, 2.3f);
    if (inked(p)) {
        lineAbove(p, c, f.at(2, -1), f.at(knee.x + 2, knee.y), water, 1.25f, kInk, 0.9f);
        penWaves(p, c, k.x, water, 7 * s, k.h, 0.75f);
    } else {
        foam(p, c, k.x, water, 3.4f * s, 1.5f * s, true, k.h, 0x9fb5a8);
    }
}

void cursedSeaMark(const Piece& p, Canvas& c, const Mark& k) {
    const float kind = roll(k, 0);
    if (leads(p, k, kCursedSea, 25) && (!leads(p, k, kCursedSea, 36) || kind > 0.84f)) mistWisp(p, c, k);
    if (leads(p, k, kCursedSea, 50)) {
        if (kind < 0.28f)
            bellTower(p, c, k);
        else if (kind < 0.44f)
            boneHand(p, c, k);
        else if (kind < 0.62f)
            deadBough(p, c, k);
        else if (kind < 0.84f)
            drownedTown(p, c, k);
        else
            drownedOnes(p, c, k);
    } else if (k.size > 0.84f && leads(p, k, kCursedSea, 36)) {
        if (kind < 0.26f)
            drownedTown(p, c, k);
        else if (kind < 0.52f)
            paleShape(p, c, k);
        else if (kind < 0.72f)
            drownedOnes(p, c, k);
    }
}

// Mist in pen: long wavering lines that roll up at an end.
void penCurl(const Piece& p, Canvas& c, const Mark& k) {
    const float s = k.size * (0.85f + 0.4f * roll(k, 2)), way = roll(k, 4) < 0.5f ? -1.0f : 1.0f;
    const auto curl = [&](float x, float y, float r, float side, float up, float length) {
        std::vector<Vec> line;
        constexpr int kSteps = 22;
        for (int i = 0; i <= kSteps; ++i) { // from its middle outward, ending at its foot
            const float t = static_cast<float>(i) / kSteps, turn = (1 - t) * 3.3f * kPi, far = r * (0.12f + 0.88f * t);
            line.push_back({x + side * std::sin(turn) * far * 1.25f, y + up * std::cos(turn) * far});
        }
        const Vec end = line.back();
        for (int i = 1; i <= 12; ++i) {
            const float t = static_cast<float>(i) / 12;
            line.push_back({end.x + side * length * t, end.y + (std::sin(t * 6.0f) * 1.7f - 1.5f * t) * up});
        }
        penPath(p, c, line, kNoWater, 0.7f, false);
    };
    curl(k.x - way * 12 * s, k.y, 5.2f * s, way, 1, 30 * s);
    if (roll(k, 3) < 0.65f) curl(k.x + way * 10 * s, k.y + 8, 3.4f * s, -way, -1, (15 + 9 * roll(k, 5)) * s);
}

void cursedSeaInk(const Piece& p, Canvas& c, const Mark& k) {
    const float kind = roll(k, 0);
    if (leads(p, k, kCursedSea, 58)) {
        if (kind < 0.38f)
            bellTower(p, c, k);
        else if (kind < 0.56f)
            boneHand(p, c, k);
        else
            deadBough(p, c, k);
    } else if (leads(p, k, kCursedSea, 38)) {
        penCurl(p, c, k);
    }
}

// ---- Glowing sea

// The drifts of light in pen: over 0 in one, up to 1 where it's brightest. Winding ribbons that get narrower until they
// end.
float driftAt(std::uint32_t seed, float x, float y) {
    const float bend = noise(seed + 320, x / 47, y / 41) - 0.5f;
    const float line = noise(seed + 321, (x + 60 * bend + y * 0.5f) / 66, (y - 52 * bend - x * 0.2f) / 40);
    const float there = ramp(0.26f, 0.62f, noise(seed + 322, x / 58, y / 52));
    return there - std::abs(line - 0.5f) * 5.5f;
}

constexpr std::uint32_t kNight = 0x1a3a55;

// The painted drifts: over 0 in one, up to 1 where it's brightest. Each is a long bent ribbon lying along the current,
// often with a branch that leaves it slowly. They get narrower until they end.
float ribbonAt(std::uint32_t seed, float x, float y, float amount) {
    constexpr float kWide = 118, kHigh = 86;
    const float open = ramp(0.40f, 0.85f, amount);
    if (open <= 0) return -1;
    const int ix = floorOf(x / kWide), iy = floorOf(y / kHigh);
    float glow = -1;
    for (int j = iy - 2; j <= iy + 2; ++j)
        for (int i = ix - 1; i <= ix + 1; ++i) {
            const std::uint32_t h = hashOf(seed + 321, i, j);
            const auto roll = [h](int n) { return Piece::rollOf(h, n); };
            const float mx = (static_cast<float>(i) + 0.2f + 0.6f * roll(1)) * kWide;
            const float my = (static_cast<float>(j) + 0.2f + 0.6f * roll(2)) * kHigh;
            const float length = 52 + 48 * roll(3), dx = x - mx, dy = y - my;
            if (roll(0) < 0.16f || dx * dx + dy * dy > 140 * 140) continue;
            const float turn = (noise(seed + 322, mx / 210, my / 210) - 0.5f) * 2.2f + (roll(4) - 0.5f) * 0.9f;
            const float cs = std::cos(turn), sn = std::sin(turn), u = (dx * cs + dy * sn) / length;
            if (std::abs(u) >= 1) continue;
            const float v = dy * cs - dx * sn, phase = 6.28f * roll(5), often = 2.6f + 1.6f * roll(6);
            const float sweep = 13 + 13 * roll(7), full = 8 + 5.5f * roll(8), bow = (roll(9) - 0.5f) * 34;
            const float line = sweep * std::sin(phase + often * u) + bow * u * u;
            const float slope = (sweep * often * std::cos(phase + often * u) + 2 * bow * u) / length;
            const auto lie = [&](float at, float steep, float wide) {
                const float in = wide * open - std::abs(v - at) / std::sqrt(1 + steep * steep);
                glow = std::max(glow, in / full);
            };
            // Widest off its middle, and swelling a little on the way.
            const float peak = (roll(10) - 0.5f) * 0.7f, part = u < peak ? (u + 1) / (peak + 1) : (1 - u) / (1 - peak);
            const float wide = full * ramp(0, 1, part) * (0.86f + 0.16f * std::sin(phase * 3 + 7 * u));
            lie(line, slope, wide);
            if (roll(11) < 0.3f) continue;
            const float from = -0.35f + 0.4f * roll(12), away = (u - from) / (1 - from); // the branch
            if (away <= 0) continue;
            const float side = (roll(13) < 0.5f ? -1.0f : 1.0f) * (24 + 14 * roll(14));
            const float thin = full * 0.62f * ramp(0, 0.25f, away) * ramp(1, 0.35f, away);
            lie(line + side * away * away, slope + 2 * side * away / ((1 - from) * length), thin);
        }
    return glow;
}

Rgb glowingSeaGround(const Spot& s) {
    Rgb water = mix(rgb(0x152f4b), rgb(0x1e4461), ramp(0.25f, 0.75f, s.broad));
    const float glow = ribbonAt(s.seed, s.x, s.y, s.amount);
    water = mix(water, rgb(0x23607a), 0.65f * ramp(-0.06f, 0.05f, glow));
    water = mix(water, rgb(0x347f8c), 0.75f * ramp(0.20f, 0.32f, glow));
    water = mix(water, rgb(0x55a3a2), 0.75f * ramp(0.48f, 0.60f, glow));
    water = mix(water, rgb(0x93cdbd), 0.7f * ramp(0.78f, 0.90f, glow));
    return mix(s.under, lit(water, 1 + s.fine * 0.03f), waterOver(s.amount));
}

// A jellyfish in pen: a dome with a frilled hem and its trailing arms.
void jellyfishInk(const Piece& p, Canvas& c, float x, float y, float r, float lean, std::uint32_t h) {
    const bool ink = inked(p);
    const Frame f{x, y, lean, 1, 1};
    if (!ink) p.oval(c, x, y - r * 0.2f, r * 2.6f, r * 2.3f, 0x4a9da0, 0.42f, true);
    const int arms = r > 5 ? 5 : 4;
    for (int i = 0; i < arms; ++i) {
        const float u = (static_cast<float>(i) + 0.5f) / static_cast<float>(arms) * 2 - 1;
        const float len = r * (1.5f + 0.9f * Piece::rollOf(h, 10 + i)), sway = Piece::rollOf(h, 20) * 6;
        Vec last = f.at(u * r * 0.75f, 0);
        for (int n = 1; n <= 6; ++n) {
            const float t = static_cast<float>(n) / 6;
            const Vec next = f.at(u * r * (0.75f - 0.15f * t) + std::sin(t * 5 + sway + u) * r * 0.22f, -len * t);
            p.line(c, last.x, last.y, next.x, next.y, ink ? 1.1f : 1.2f, ink ? kInk : 0x7dbdb4,
                   ink ? 0.75f : 0.6f * (1 - 0.75f * t));
            last = next;
        }
    }
    std::vector<Vec> dome;
    for (int i = 0; i <= 10; ++i) {
        const float t = kPi * static_cast<float>(i) / 10;
        dome.push_back(f.at(-std::cos(t) * r, std::sin(t) * r * 0.95f));
    }
    for (int i = 1; i < 6; ++i) // a frilled hem
        dome.push_back(f.at(r - 2 * r * static_cast<float>(i) / 6, i & 1 ? -r * 0.22f : r * 0.02f));
    if (ink) {
        drawn(p, c, dome, kNoWater, 0xe0dbba);
        return;
    }
    fill(p, c, dome, kNoWater, 0.82f, [&](float px, float py, float in) {
        const Vec at = f.from(px, py);
        const float light = ramp(0.9f, -0.5f, (at.x * 0.7f - at.y * 0.7f + r * 0.5f) / r);
        return mix(rgb(0x4e9b9d), rgb(0xa5d6c6), 0.25f + 0.5f * light + 0.25f * ramp(1.8f, 0.4f, in));
    });
}

// Living lights below the surface. `turn`: which way they swim; they have no dark edge, and what is deeper in them or
// farther down takes the water's color.
struct Glower {
    const Piece& p;
    Canvas& c;
    float x, y, r, turn;
    std::uint32_t h;

    float roll(int i) const { return Piece::rollOf(h, i); }
    Frame frame() const { return {x, y, turn, 1, r}; }
    static Rgb tone(float bright) { return mix(rgb(0x2f6f80), rgb(0xa9dccb), bright); }
    void arm(const std::vector<Vec>& at, float wide, float a, float bright) const {
        std::vector<Bend> line;
        for (std::size_t i = 0; i < at.size(); ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(at.size() - 1);
            const Vec v = frame().at(at[i].x, at[i].y);
            line.push_back({v.x, v.y, wide * (1 - 0.75f * t)});
        }
        ribbon(p, c, line, packed(tone(bright)), a, 0.9f);
    }

    // A tall bell with a frilled hem and long trailing arms.
    void bell() const {
        const Frame f = frame();
        for (int i = 0; i < 5; ++i) {
            const float u = -0.7f + 0.35f * static_cast<float>(i), len = 1.9f + 1.4f * roll(10 + i),
                        from = 6 * roll(20);
            std::vector<Vec> at;
            for (int n = 0; n <= 8; ++n) {
                const float t = static_cast<float>(n) / 8;
                at.push_back({u * (1 - 0.3f * t) + 0.24f * t * std::sin(t * 6 + from + u), 0.1f - len * t});
            }
            arm(at, i == 2 ? 1.0f : 0.65f, 0.75f, i == 2 ? 0.55f : 0.35f);
        }
        std::vector<Vec> dome;
        for (int i = 0; i <= 12; ++i) {
            const float t = kPi * static_cast<float>(i) / 12;
            dome.push_back(f.at(-std::cos(t) * (1 - 0.08f * std::sin(t)), 1.25f * std::sin(t)));
        }
        for (int i = 1; i < 8; ++i) dome.push_back(f.at(1 - 0.25f * static_cast<float>(i), i & 1 ? -0.2f : 0.04f));
        sunk(p, c, dome, 0.92f, 0.6f, 0, [&](float px, float py, float in) {
            const Vec at = f.from(px, py);
            const float seam = std::abs(std::sin(at.x / std::max(0.3f, 1.05f - at.y * 0.5f) * 6.5f));
            const float core = ramp(0.55f, 0.3f, std::hypot(at.x, (at.y - 0.45f) * 1.2f));
            return tone(0.28f + 0.30f * ramp(0.4f, -0.8f, at.x - at.y * 0.8f) + 0.35f * ramp(1.6f, 0.5f, in) +
                        0.32f * core - 0.10f * seam);
        });
    }

    // A flat saucer seen a little from above, a clover of light in it and a few broad arms trailing below.
    void saucer() const {
        const Frame f = frame();
        const float drift = (roll(23) - 0.5f) * 1.2f;
        for (int i = 0; i < 4; ++i) {
            const float u = -0.45f + 0.3f * static_cast<float>(i);
            std::vector<Vec> at;
            for (int n = 0; n <= 7; ++n) {
                const float t = static_cast<float>(n) / 7, len = 1.15f + 0.5f * roll(30 + i);
                at.push_back({u + drift * t * t + 0.12f * std::sin(t * 7 + 5 * roll(24) + u), -0.45f - len * t});
            }
            arm(at, 1.3f, 0.75f, 0.42f);
        }
        std::vector<Vec> disc;
        for (int i = 0; i < 20; ++i) {
            const float t = 2 * kPi * static_cast<float>(i) / 20, far = i & 1 ? 0.96f : 1.03f;
            disc.push_back(f.at(std::cos(t) * far, std::sin(t) * far * 0.64f));
        }
        sunk(p, c, disc, 0.9f, 0.6f, 0, [&](float px, float py, float in) {
            const Vec at = f.from(px, py);
            const float d = std::hypot(at.x, at.y / 0.64f), t = std::atan2(at.y / 0.64f, at.x);
            const float leaf = 0.28f + 0.26f * std::abs(std::cos(2 * t));
            return tone(0.22f + 0.40f * ramp(1.5f, 0.5f, in) + 0.45f * ramp(0.13f, 0.05f, std::abs(d - leaf)) -
                        0.1f * at.x);
        });
    }

    // A ray, dark in the middle, light along its wings and in rows of spots.
    void ray() const {
        const Frame f = frame();
        arm({{0, -0.7f}, {0.10f, -1.4f}, {-0.05f, -2.3f}}, 0.8f, 0.85f, 0.4f);
        std::vector<Vec> body;
        constexpr std::array<Vec, 9> kHalf = {{{0, 0.72f},
                                               {0.17f, 0.76f},
                                               {0.24f, 1.02f},
                                               {0.34f, 0.70f},
                                               {0.95f, 0.36f},
                                               {1.62f, -0.34f},
                                               {0.98f, -0.20f},
                                               {0.42f, -0.46f},
                                               {0.12f, -0.85f}}};
        const float beat = 0.75f + 0.25f * roll(21); // one wing is nearer than the other
        for (const Vec& v : kHalf) body.push_back(f.at(v.x, v.y));
        for (std::size_t i = kHalf.size(); i-- > 1;) body.push_back(f.at(-kHalf[i].x * beat, kHalf[i].y));
        sunk(p, c, body, 0.92f, 0.6f, 0, [&](float px, float py, float in) {
            const Vec at = f.from(px, py);
            const float su = std::abs(at.x) * 3.6f + 0.2f,
                        dot = std::hypot(su - std::floor(su) - 0.5f, (at.y + at.x * at.x * 0.35f - 0.12f) * 3.2f);
            return tone(0.10f + 0.75f * ramp(1.8f, 0.5f, in) + 0.6f * ramp(0.34f, 0.16f, dot) - 0.08f * at.x);
        });
    }

    // Small fish going one way, most of them in the middle of the shoal.
    void shoal() const {
        const float way = roll(22) < 0.5f ? -1.0f : 1.0f;
        constexpr int kFish = 11;
        for (int i = 0; i < kFish; ++i) {
            const float u = ((static_cast<float>(i) + roll(60 + i)) / kFish - 0.5f) * 5.2f,
                        v = (roll(100 + i) - 0.5f) * 3.0f * (1.1f - std::abs(u) * 0.28f);
            const float fx = x + u * r, fy = y - v * r + 0.10f * u * u * r, len = r * (0.52f + 0.24f * roll(120 + i));
            const Frame f{fx, fy, turn - 0.2f * u * way + 0.3f * (roll(140 + i) - 0.5f), way, len};
            const std::vector<Vec> fish{f.at(1, 0),      f.at(0.35f, 0.36f),  f.at(-0.55f, 0.1f),  f.at(-1.1f, 0.42f),
                                        f.at(-0.95f, 0), f.at(-1.1f, -0.42f), f.at(-0.55f, -0.1f), f.at(0.35f, -0.36f)};
            const float bright = 0.35f + 0.55f * roll(160 + i);
            sunk(p, c, fish, 0.9f, 0.6f, 0, [&](float, float, float) { return tone(bright); });
        }
    }
};

void glowingSeaMark(const Piece& p, Canvas& c, const Mark& k) {
    const float kind = roll(k, 0), a = roll(k, 1), way = roll(k, 4) < 0.5f ? -1.0f : 1.0f,
                lean = (roll(k, 5) - 0.5f) * 0.9f;
    const auto one = [&](float dx, float dy, float r, float turn, int salt) {
        return Glower{p, c, k.x + way * dx, k.y + dy, r * k.size, turn, hashOf(k.h, salt, 3)};
    };
    if (leads(p, k, kGlowingSea, 54)) {
        if (kind < 0.42f) { // a few bells of all sizes
            one(14, -12, 4.0f, lean + 0.2f, 1).bell();
            if (a > 0.4f) one(-12, -5, 3.0f, lean - 0.25f, 2).bell();
            one(0, 0, 7 + 2 * a, lean, 3).bell();
        } else if (kind < 0.72f) {
            one(13, 7, 4.5f, lean * 0.5f, 1).saucer();
            one(0, 0, 8 + 2.5f * a, lean * 0.5f, 2).saucer();
        } else {
            one(0, 0, 10 + 3 * a, lean * 2.2f, 1).ray();
        }
    } else if (k.size > 0.84f && leads(p, k, kGlowingSea, 34)) {
        if (kind < 0.55f)
            one(0, 0, 6.5f, lean * 0.6f, 1).shoal();
        else if (kind < 0.8f)
            one(0, 0, 4.5f + a, lean, 1).bell();
    }
}

// The drifts in dots, close together where they shine most.
float glowingSeaTexture(std::uint32_t seed, float x, float y) {
    const float glow = 0.6f * driftAt(seed, x, y) + 0.25f;
    if (glow <= 0.05f) return 0;
    // One dot in each cell of a grid that is turned and bent, so that no rows show.
    constexpr float kGap = 4.4f;
    const float bend = noise(seed + 325, x / 23, y / 19) * 9;
    const float u = (x * 0.83f + y * 0.56f + bend) / kGap, v = (y * 0.83f - x * 0.56f + bend) / kGap;
    const std::uint32_t h = hashOf(seed + 326, floorOf(u), floorOf(v));
    if (unitOf(h) > glow * 1.5f) return 0;
    const float dx = u - std::floor(u) - 0.24f - 0.52f * unitOf(h >> 7),
                dy = v - std::floor(v) - 0.24f - 0.52f * unitOf(h >> 16);
    const float r = 0.55f + 0.5f * unitOf(h >> 11);
    return 0.75f * std::clamp(r + 0.5f - std::sqrt(dx * dx + dy * dy) * kGap, 0.0f, 1.0f);
}

void glowingSeaInk(const Piece& p, Canvas& c, const Mark& k) {
    const float s = k.size;
    if (leads(p, k, kGlowingSea, 62)) {
        jellyfishInk(p, c, k.x, k.y, (5.4f + 1.6f * roll(k, 1)) * s, (roll(k, 5) - 0.5f) * 0.7f, k.h);
        if (roll(k, 2) < 0.6f)
            jellyfishInk(p, c, k.x + 14 * s, k.y - 8 * s, 3.6f * s, (roll(k, 6) - 0.5f) * 0.8f, k.h + 1);
    } else if (leads(p, k, kGlowingSea, 34) && roll(k, 0) < 0.7f) { // a point of light
        const float r = (2.6f + 1.6f * roll(k, 1)) * s;
        for (int i = 0; i < 8; ++i) {
            const float turn = kPi * static_cast<float>(i) / 4, far = i & 1 ? r * 0.7f : r * 1.25f;
            p.line(c, k.x + std::cos(turn) * r * 0.45f, k.y + std::sin(turn) * r * 0.45f, k.x + std::cos(turn) * far,
                   k.y + std::sin(turn) * far, 1.0f, kInk, 0.65f);
        }
    }
}

// ---- Boiling sea

Rgb boilingSeaGround(const Spot& s) {
    Rgb water = mix(rgb(0x486d70), rgb(0x5c8482), ramp(0.25f, 0.75f, s.broad));
    // Hot water wells up in pale patches, laced with foam.
    const float sway = noise(s.seed + 334, s.x / 40, s.y / 40) * 34;
    const float well = turned(s.seed + 335, s.x + sway, s.y - sway, 56, 34) * 0.75f +
                       turned(s.seed + 337, s.y, s.x, 17, 21) * 0.25f - 0.4f * ramp(0.9f, 0.4f, s.amount);
    water = mix(water, rgb(0x7a9d96), 0.6f * ramp(0.46f, 0.50f, well));
    water = mix(water, rgb(0x99b3a9), 0.6f * ramp(0.60f, 0.64f, well));
    const float lace = netAt(s.seed, s.x, s.y);
    water = mix(water, rgb(0xd9e5dc), lace * (0.09f + 0.17f * ramp(0.46f, 0.50f, well)));
    return mix(s.under, lit(water, 1 + s.fine * 0.03f), waterOver(s.amount));
}

// Rings where bubbles come up and burst, in pen.
void penBubbles(const Piece& p, Canvas& c, float x, float y, float s, int count, std::uint32_t h) {
    for (int i = 0; i < count; ++i) {
        const float turn = 6.28f * Piece::rollOf(h, 10 + i),
                    far = i == 0 ? 0.0f : (4 + 7 * Piece::rollOf(h, 20 + i)) * s;
        const float bx = x + std::cos(turn) * far, by = y + std::sin(turn) * far * 0.65f;
        const float size = Piece::rollOf(h, 30 + i), r = (1.3f + 2.3f * size * size) * s;
        p.oval(c, bx, by, r + 0.7f, r * 0.85f + 0.7f, kInk, 0.8f);
        p.oval(c, bx, by, r - 0.5f, r * 0.85f - 0.5f, 0xd8d3b0, 1);
    }
}

// A bubble at the surface: a small dome, lit from the top left.
void bubble(const Piece& p, Canvas& c, float x, float y, float r) {
    p.shaded(c, x - r - 1, y - r - 1, x + r + 1, y + r + 1, 0xb3cbc2, [&](float px, float py) {
        const float dx = (px - x) / r, dy = (py - y) / (r * 0.88f), d = std::sqrt(dx * dx + dy * dy);
        const float glint = ramp(0.55f, 0.2f, std::hypot(dx + 0.38f, dy + 0.4f));
        const float light = 0.98f - 0.16f * (dx + dy) * 0.7f + 0.28f * glint - 0.42f * ramp(0.62f, 0.95f, d);
        return std::pair{std::clamp((1 - d) * r + 0.5f, 0.0f, 1.0f), light};
    });
}

// Water boiling over one spot: it swells up smooth and pale in two steps, and bubbles crowd in its middle.
void boil(const Piece& p, Canvas& c, float x, float y, float r, std::uint32_t h) {
    const auto roll = [&](int n) { return Piece::rollOf(h, n); };
    const float flat = 0.5f + 0.12f * roll(1);
    p.shape(c, x - r * 1.5f, y - r, x + r * 1.5f, y + r, 0xa9c4ba, [&](float px, float py) {
        const float dx = (px - x) / r, dy = (py - y) / (r * flat), d = std::sqrt(dx * dx + dy * dy) + 0.001f;
        const float in = 0.72f + 0.55f * noise(h, 9 + dx / d * 1.7f, 9 + dy / d * 1.7f) - d;
        return 0.38f * ramp(-0.05f, 0.05f, in) + 0.34f * ramp(0.33f, 0.42f, in);
    });
    const int count = 3 + static_cast<int>(r * 0.35f + 2.5f * roll(2));
    for (int i = 0; i < count; ++i) { // from the back to the front
        const float v = 2 * (static_cast<float>(i) + 0.5f) / static_cast<float>(count) - 1;
        const float bx = x + (roll(10 + i) - 0.5f) * 1.5f * r * std::sqrt(1 - v * v), size = roll(30 + i);
        bubble(p, c, bx, y + v * r * flat * 0.7f, 1.2f + 2.0f * size * size);
    }
}

// Water warmed by the rock below: two drawn steps, with a lobed edge.
void warmth(const Piece& p, Canvas& c, float x, float y, float r, std::uint32_t h) {
    for (int step = 0; step < 2; ++step) {
        const float wide = step ? r * 0.66f : r, flat = 0.55f;
        p.shape(c, x - wide * 1.4f, y - wide * 0.9f, x + wide * 1.4f, y + wide * 0.9f, step ? 0x9a937c : 0x74908a,
                [&](float px, float py) {
                    const float dx = (px - x) / wide, dy = (py - y) / (wide * flat),
                                d = std::sqrt(dx * dx + dy * dy) + 0.001f;
                    const float edge = 0.68f + 0.6f * noise(h + 40, 9 + dx / d * 1.6f, 9 + dy / d * 1.6f);
                    return 0.62f * ramp(-0.9f, 0.9f, (edge - d) * wide * 0.7f);
                });
    }
}

// Black volcanic rock out of the water. `at`: its outline from the left foot over the top to the right foot. Its lit
// faces and its dark ones meet along a crooked ridge from (`mid`, its top) down.
void rock(const Piece& p, Canvas& c, const std::vector<Vec>& at, float mid, float slant, float water, float high,
          std::uint32_t h) {
    if (inked(p)) {
        drawn(p, c, at, water, 0xc4b9a0);
        for (int i = 0; i < 4; ++i) { // shade down its right side
            const float t = 0.25f + 0.19f * static_cast<float>(i), right = at.back().x;
            const float x = mid + (right - mid) * t * 0.8f, top = water - high * (1 - t) * 0.86f;
            lineAbove(p, c, {x, top + 1}, {x - (right - mid) * 0.13f, top + high * 0.34f}, water, 1.1f, kInk, 0.65f);
        }
        return;
    }
    solid(p, c, at, water, 0x5a504d, [&](float px, float py) {
        const float down = std::clamp((py - water + high) / high, 0.0f, 1.0f);
        const float ridge = mid + slant * down + (noise(h + 2, py / 3.5f, 2) - 0.5f) * 5 * down;
        const float side = px - ridge, grain = (noise(h + 5, px / 1.9f, py / 2.8f) - 0.5f) * 0.2f;
        const float gully = 0.22f * ramp(0.62f, 0.72f, noise(h + 6, (px - mid) / (1.5f + 2.5f * down), py / 9));
        return (side < 0 ? 1.24f : 0.72f) + grain - gully - 0.30f * ramp(0.8f, 1, down);
    });
}

// A crack with a dull glow in it, running down from a place.
void glowCrack(const Piece& p, Canvas& c, Vec from, float slant, float length, std::uint32_t h) {
    if (inked(p)) return;
    Vec last = from;
    for (int i = 1; i <= 4; ++i) {
        const float t = static_cast<float>(i) / 4;
        const Vec next{from.x + slant * t + (Piece::rollOf(h, 30 + i) - 0.5f) * 3.4f, from.y + length * t};
        p.line(c, last.x, last.y, next.x, next.y, 2.3f - 1.1f * t, 0x2a1d1a, 0.9f);
        p.line(c, last.x, last.y, next.x, next.y, 1.3f - 0.8f * t, 0xad5c30, 1);
        last = next;
    }
}

// Where a vent's steam comes out.
using Mouths = std::vector<Vec>;

// A small cone with an open top.
Mouths coneVent(const Piece& p, Canvas& c, float x, float water, float W, float H, bool hot, std::uint32_t h) {
    const auto r = [&](int n) { return Piece::rollOf(h, n); };
    const float mouth = W * (0.26f + 0.08f * r(1)), mid = x + (r(2) - 0.5f) * W * 0.4f, tip = (r(3) - 0.5f) * 2.4f;
    std::vector<Vec> cone;
    constexpr int kSteps = 6;
    for (int side = -1; side <= 1; side += 2) {
        const float way = static_cast<float>(side);
        for (int n = 0; n <= kSteps; ++n) {
            const int i = side < 0 ? n : kSteps - n;
            const float t = static_cast<float>(i) / kSteps,
                        jag = i % kSteps ? (r((side < 0 ? 10 : 20) + i) - 0.5f) * W * 0.22f : 0;
            const float foot = x + way * W, top = mid + way * mouth;
            cone.push_back({foot + (top - foot) * std::pow(t, 0.72f) + jag, water + 2 - (H + 2 - way * tip) * t});
        }
        if (side < 0) cone.push_back({mid, water - H + mouth * 0.3f});
    }
    const float bowl = std::max(1.2f, mouth * 0.42f), slant = (r(4) - 0.3f) * W * 0.5f;
    rock(p, c, cone, mid, slant, water, H, h);
    if (inked(p)) {
        p.oval(c, mid, water - H, mouth, bowl, kInk, 0.9f);
        p.oval(c, mid, water - H, mouth - 1.1f, bowl - 0.9f, 0xb09f83, 1);
    } else {
        p.oval(c, mid, water - H + 0.3f, mouth - 0.4f, bowl, 0x1d1615, 1);
        if (hot) {
            p.oval(c, mid, water - H + 0.3f + bowl * 0.3f, mouth * 0.6f, bowl * 0.5f, 0xa8562c, 1);
            glowCrack(p, c, {mid + mouth * 0.1f, water - H + bowl}, slant, H * 0.6f, h);
        }
    }
    return {{mid, water - H}};
}

// Chimneys: tall narrow stacks of uneven height, leaning on each other.
Mouths chimneys(const Piece& p, Canvas& c, float x, float water, float W, float H, std::uint32_t h) {
    Mouths out;
    constexpr std::array<int, 4> kOrder = {1, 3, 0, 2}; // the back ones first
    for (const int i : kOrder) {
        const auto r = [&](int n) { return Piece::rollOf(h, 10 * i + n); };
        const float u = (static_cast<float>(i) - 1.5f) / 1.5f, foot = x + u * W * 0.8f, w = W * (0.27f + 0.10f * r(1));
        const float high = H * (i == 1   ? 1.25f
                                : i == 2 ? 0.95f
                                         : 0.45f + 0.35f * r(2)),
                    lean = u * 2 + (r(3) - 0.5f) * 3;
        const float base = water + (i & 1 ? -1.5f : 1.0f), top = base - high, tx = foot + lean;
        const std::vector<Vec> stack{{foot - w * 1.35f, base + 2},
                                     {foot - w * 0.8f + lean * 0.4f, base - high * 0.4f},
                                     {foot - w * 0.95f + lean * 0.55f, base - high * 0.52f},
                                     {tx - w * 0.62f, top + 1},
                                     {tx - w * 0.2f, top - 0.8f},
                                     {tx + w * 0.62f, top + 0.4f},
                                     {foot + w * 0.72f + lean * 0.7f, base - high * 0.66f},
                                     {foot + w + lean * 0.5f, base - high * 0.45f},
                                     {foot + w * 1.45f, base + 2}};
        rock(p, c, stack, tx, -lean * 0.8f, base, high, h + static_cast<std::uint32_t>(i));
        if (!inked(p)) p.oval(c, tx, top + 0.6f, w * 0.42f, 0.8f, 0x1d1615, 1);
        if (i == 1 || i == 2) out.push_back({tx, top});
        if (i == 2) glowCrack(p, c, {tx, top + 3}, -lean * 0.6f, high * 0.55f, h);
    }
    return out;
}

// A low broken ring of rock with water boiling in it.
Mouths ringVent(const Piece& p, Canvas& c, float x, float water, float W, float H, std::uint32_t h) {
    const auto side = [&](bool front) { // half of the ring as a ridge of uneven height
        std::vector<Vec> ridge;
        constexpr int kSteps = 12;
        for (int i = 0; i <= kSteps; ++i) {
            const float t = kPi * static_cast<float>(i) / kSteps, bow = std::sin(t) * W * 0.36f;
            const float high = H * (front ? 0.42f : 0.80f) * (0.55f + 0.9f * Piece::rollOf(h, (front ? 60 : 40) + i));
            ridge.push_back({x - std::cos(t) * W, water + (front ? bow : -bow) - high * (i % kSteps ? 1.0f : 0.5f)});
        }
        for (int i = kSteps; i >= 0; --i) {
            const float t = kPi * static_cast<float>(i) / kSteps, bow = std::sin(t) * W * 0.36f;
            const float out = i % kSteps ? 1.0f : 1.12f;
            ridge.push_back({x - std::cos(t) * W * out, water + (front ? bow : -bow) + 2.2f});
        }
        rock(p, c, ridge, x + W * 0.25f, W * 0.2f, water + (front ? W * 0.36f + 2 : 2.0f),
             H + (front ? W * 0.36f : 0.0f), h + (front ? 1U : 0U));
    };
    side(false);
    p.oval(c, x, water, W * 0.86f, W * 0.32f, inked(p) ? 0xd8d3b0 : 0x86a79c, 1);
    if (inked(p)) {
        penBubbles(p, c, x, water, 0.6f, 3, h);
    } else {
        boil(p, c, x, water, W * 0.62f, h + 4);
    }
    side(true);
    glowCrack(p, c, {x - W * 0.45f, water + W * 0.30f - H * 0.3f}, 2, H * 0.4f, h);
    return {{x - W * 0.15f, water - 2}};
}

// A split ridge: two leaning blocks with a glowing cleft between them.
Mouths splitVent(const Piece& p, Canvas& c, float x, float water, float W, float H, std::uint32_t h) {
    const auto r = [&](int n) { return Piece::rollOf(h, n); };
    const float gap = W * 0.12f;
    const std::vector<Vec> left{{x - W * 1.15f, water + 2},         {x - W * 0.95f, water - H * (0.35f + 0.2f * r(1))},
                                {x - W * 0.6f, water - H * 0.62f},  {x - W * 0.42f, water - H * 1.05f},
                                {x - W * 0.12f, water - H * 0.86f}, {x - gap, water - H * 0.4f},
                                {x - gap * 0.4f, water + 2}};
    const std::vector<Vec> right{{x + gap * 0.2f, water + 2},
                                 {x + gap * 0.9f, water - H * 0.45f},
                                 {x + W * 0.34f, water - H * 0.80f},
                                 {x + W * 0.52f, water - H * 0.6f},
                                 {x + W * 0.82f, water - H * (0.42f + 0.18f * r(2))},
                                 {x + W * 1.2f, water + 2}};
    if (!inked(p)) {
        const std::vector<Vec> cleft{{x - W * 0.2f, water - H * 0.6f},
                                     {x + W * 0.26f, water - H * 0.6f},
                                     {x + W * 0.2f, water},
                                     {x - W * 0.15f, water}};
        fill(p, c, cleft, water, 1, [&](float, float y, float) {
            return mix(rgb(0xad5c30), rgb(0x2a1d1a), ramp(water - H * 0.12f, water - H * 0.5f, y));
        });
    }
    rock(p, c, left, x - W * 0.42f, W * 0.12f, water, H, h);
    rock(p, c, right, x + W * 0.36f, W * 0.1f, water, H * 0.8f, h + 1);
    return {{x + W * 0.03f, water - H * 0.55f}};
}

// A vent that doesn't reach the surface: dark rock in the water's color, a dull glow, bubbles rising from it.
void sunkenVent(const Piece& p, Canvas& c, const Mark& k) {
    const float s = k.size * (0.9f + 0.4f * roll(k, 6)), way = roll(k, 4) < 0.5f ? -1.0f : 1.0f;
    const Frame f{k.x, k.y + 3, 0, way, s};
    const float a = roll(k, 7), b = roll(k, 8);
    const std::vector<Vec> body{
        f.at(-12, -1),          f.at(-8.5f, 2.5f),        f.at(-6, 3),    f.at(-3.6f, 9 + 3 * a),
        f.at(-1, 8.5f + 3 * a), f.at(1.2f, 9.5f + 3 * a), f.at(3, 4.5f),  f.at(5.2f, 3.8f),
        f.at(6.6f, 6 + 3 * b),  f.at(8.6f, 5.6f + 3 * b), f.at(10, 1.6f), f.at(13, -1.5f),
        f.at(4, -3.6f),         f.at(-6, -3.4f)};
    sunk(p, c, body, 0.9f, 1.2f, 0.16f, [&](float x, float y, float in) {
        const Vec at = f.from(x, y);
        const float face = noise(k.h + 6, at.x / 2.6f, at.y / 7);
        return mix(lit(rgb(0x4a5552), 1.15f - 0.35f * ramp(0.4f, 0.6f, face) + 0.12f * ramp(2, 0.5f, in)),
                   rgb(0x55797a), 0.30f + 0.62f * ramp(5, -3, at.y));
    });
    const Vec mouth = f.at(-1, 8.2f + 3 * a);
    p.oval(c, mouth.x, mouth.y, 1.7f * s, 0.9f * s, 0x8f6a50, 0.7f);
    for (int i = 0; i < 7; ++i) { // the bubbles, bigger toward the surface
        const float t = static_cast<float>(i) / 6, r = 0.6f + 1.2f * t * roll(k, 30 + i);
        const float bx = mouth.x + (roll(k, 20 + i) - 0.5f) * 7 * t, by = mouth.y - 2 - 13 * t * s;
        p.oval(c, bx, by, r + 0.5f, r * 0.9f + 0.5f, 0xcfe0d6, 0.35f + 0.45f * t);
        if (r > 1) p.oval(c, bx, by, r - 0.2f, r * 0.8f - 0.2f, 0x6b918c, 0.8f);
    }
}

// Pen lines that rise and curl off: steam.
void penSteam(const Piece& p, Canvas& c, float x, float y, float high, std::uint32_t h) {
    std::vector<Vec> line;
    for (int i = 0; i <= 12; ++i) {
        const float t = static_cast<float>(i) / 12;
        line.push_back({x + std::sin(t * 6.5f + Piece::rollOf(h, 5)) * (1 + 2.2f * t) + t * 3, y - high * t});
    }
    const Vec end = line.back();
    for (int i = 1; i <= 10; ++i) { // the curl at its end
        const float turn = 0.55f * static_cast<float>(i), r = 2.4f - 0.14f * static_cast<float>(i);
        line.push_back({end.x + 2.4f - std::cos(turn) * r, end.y - std::sin(turn) * r});
    }
    penPath(p, c, line, kNoWater, 0.62f, false);
}

// Vents above water: one of four sorts, and often a lesser cone beside it.
void ventGroup(const Piece& p, Canvas& c, const Mark& k) {
    const bool ink = inked(p);
    const float a = roll(k, 1), b = roll(k, 2), way = roll(k, 4) < 0.5f ? -1.0f : 1.0f, water = k.y, sort = roll(k, 6);
    const float s = k.size * (ink ? 0.92f : 1.08f);
    const bool ring = sort >= 0.60f && sort < 0.80f, second = roll(k, 3) < 0.65f && !ring;
    const float W = (ring ? 13 + 4 * a : 9 + 4 * a) * s, H = (ring ? 6 + 2 * b : 11 + 6 * b) * s;
    const float x2 = k.x + way * W * 1.55f, w2 = W * (ink ? 0.55f : 0.48f), deep = ring ? W * 0.36f : 0.0f;
    if (!ink) {
        warmth(p, c, k.x, water + 1, W * 2.1f, k.h);
        foam(p, c, k.x, water, W * 1.08f, W * 0.3f + deep, false, k.h);
    }
    if (second) {
        if (!ink) foam(p, c, x2, water - 3, w2, w2 * 0.35f, false, k.h + 3);
        coneVent(p, c, x2, water - 3, w2, H * 0.5f, false, k.h + 3);
        if (!ink) foam(p, c, x2, water - 3, w2, w2 * 0.35f, true, k.h + 3);
    }
    const Mouths mouths = sort < 0.32f   ? coneVent(p, c, k.x, water, W, H, true, k.h)
                          : sort < 0.60f ? chimneys(p, c, k.x, water, W, H, k.h)
                          : ring         ? ringVent(p, c, k.x, water, W, H, k.h)
                                         : splitVent(p, c, k.x, water, W, H, k.h);
    if (ink) {
        penWaves(p, c, k.x, water + deep + (ring ? 3.0f : 0.0f), W * 1.15f, k.h, 0.75f);
        for (std::size_t i = 0; i < mouths.size(); ++i)
            penSteam(p, c, mouths[i].x, mouths[i].y - 2, (i ? 8 : 12) * s, k.h + static_cast<std::uint32_t>(i));
        return;
    }
    foam(p, c, k.x, water, W * 1.08f, W * 0.3f + deep, true, k.h);
    for (std::size_t i = 0; i < mouths.size(); ++i)
        steam(p, c, mouths[i].x, mouths[i].y - 1, (i ? 13.0f : 20.0f) * s,
              (ring ? 5.0f
               : i  ? 3.0f
                    : 4.2f) *
                  s,
              0.85f, k.h + 7 * static_cast<std::uint32_t>(i));
}

void boilingSeaMark(const Piece& p, Canvas& c, const Mark& k) {
    if (leads(p, k, kBoilingSea, 60)) {
        ventGroup(p, c, k);
    } else if (k.size > 0.84f && leads(p, k, kBoilingSea, 34)) {
        if (roll(k, 0) < 0.5f)
            sunkenVent(p, c, k);
        else
            boil(p, c, k.x, k.y, (10 + 5 * roll(k, 1)) * k.size, k.h);
    } else if (k.size > 0.88f && roll(k, 0) < 0.6f && leads(p, k, kBoilingSea, 26)) {
        boil(p, c, k.x, k.y, (5.5f + 2.5f * roll(k, 1)) * k.size, k.h);
    }
}

void boilingSeaInk(const Piece& p, Canvas& c, const Mark& k) {
    if (leads(p, k, kBoilingSea, 56))
        ventGroup(p, c, k);
    else if (k.size > 0.78f && roll(k, 0) < 0.42f)
        penBubbles(p, c, k.x, k.y, 0.9f * k.size, 3 + static_cast<int>(2.9f * roll(k, 1)), k.h);
    else if (leads(p, k, kBoilingSea, 32))
        penSteam(p, c, k.x, k.y, 12, k.h);
}

} // namespace

const Art kShipGraveyard = [] {
    Art a;
    a.ground = shipGraveyardGround;
    a.border = waterBorder;
    a.mark = shipGraveyardMark;
    a.spacing = {25.0f, 0.8f};
    a.tint = 0x93a698;
    a.ink = shipGraveyardInk;
    a.inkSpacing = {28.0f, 0.85f};
    a.room = 20;
    return a;
}();
const Art kCursedSea = [] {
    Art a;
    a.ground = cursedSeaGround;
    a.border = waterBorder;
    a.mark = cursedSeaMark;
    a.spacing = {27.0f, 0.8f};
    a.tint = 0x849b88;
    a.ink = cursedSeaInk;
    a.inkSpacing = {27.0f, 0.85f};
    a.room = 18;
    return a;
}();
const Art kGlowingSea = [] {
    Art a;
    a.ground = glowingSeaGround;
    a.border = waterBorder;
    a.mark = glowingSeaMark;
    a.spacing = {24.0f, 0.8f};
    a.tint = 0xb2c8bf;
    a.texture = glowingSeaTexture;
    a.ink = glowingSeaInk;
    a.inkSpacing = {25.0f, 0.85f};
    a.room = 16;
    return a;
}();
const Art kBoilingSea = [] {
    Art a;
    a.ground = boilingSeaGround;
    a.border = waterBorder;
    a.mark = boilingSeaMark;
    a.spacing = {24.0f, 0.8f};
    a.tint = 0xa9b0a0;
    a.ink = boilingSeaInk;
    a.inkSpacing = {25.0f, 0.85f};
    a.room = 18;
    return a;
}();

} // namespace dnd::paint
