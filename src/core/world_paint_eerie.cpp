// The sea where it is strange, in both looks.
#include "core/world_paint_art.h"

namespace dnd::paint {

namespace {

using Mark = Piece::Mark;
using Vec = Piece::Vec;

constexpr float kPi = 3.14159f;

// ---- Shared by them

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

// ---- Cursed sea

constexpr std::uint32_t kGloom = 0x1c3735;

Rgb cursedSeaGround(const Spot& s) {
    Rgb water = mix(rgb(0x162d2e), rgb(0x26463f), ramp(0.25f, 0.75f, s.broad));
    const float sway = noise(s.seed + 311, s.x / 60, s.y / 60) * 50; // the bottom falls away in ledges here too
    const float ledge = turned(s.seed + 312, s.x + sway, s.y - sway, 90, 34);
    water = lit(water, 1.12f - 0.13f * ramp(0.42f, 0.46f, ledge) - 0.15f * ramp(0.60f, 0.64f, ledge));
    // Mist lying on it, drawn out along a slow drift of air and gathered in a few places.
    const float bend = (noise(s.seed + 315, s.x / 130, s.y / 90) - 0.5f) * 90;
    const float mist = noise(s.seed + 316, s.x / 120, (s.y + bend) / 30) * 0.6f +
                       noise(s.seed + 317, s.x / 58, (s.y + bend) / 11) * 0.28f +
                       noise(s.seed + 319, s.x / 30, (s.y + bend) / 6) * 0.12f;
    const float there = ramp(0.40f, 0.75f, noise(s.seed + 318, s.x / 150, s.y / 110)) * ramp(0.4f, 0.8f, s.amount);
    water = mix(water, rgb(0x9db5a6), 0.42f * there * ramp(0.42f, 0.85f, mist));
    return mix(s.under, lit(water, 1 + s.fine * 0.03f), waterOver(s.sea));
}

// One of the drowned, standing in the depths: a hooded shape that fades downward.
void drownedOne(const Piece& p, Canvas& c, const Mark& k) {
    const Frame f{k.x, k.y + 6, (roll(k, 5) - 0.5f) * 0.22f, roll(k, 4) < 0.5f ? -1.0f : 1.0f, k.size};
    // A bowed hood, sloping shoulders, a long robe in rags at its foot.
    const std::vector<Vec> robe{f.at(1.6f, 22),     f.at(2.5f, 19.4f), f.at(2.7f, 17),  f.at(1.9f, 15),
                                f.at(3.4f, 12.8f),  f.at(3.8f, 7),     f.at(4.2f, 0),   f.at(2.8f, 2.4f),
                                f.at(1.8f, -2),     f.at(0.4f, 1.6f),  f.at(-1.5f, -1), f.at(-2.5f, 2.2f),
                                f.at(-4.0f, -0.6f), f.at(-3.6f, 7),    f.at(-3.1f, 13), f.at(-1.5f, 15.4f),
                                f.at(-1.5f, 18),    f.at(0, 20.6f)};
    const Rgb pale = mix(rgb(0x9fb1a0), rgb(kGloom), 0.62f);
    sunk(p, c, robe, 0.75f, 1.2f, 0, [&](float px, float py, float) {
        const Vec at = f.from(px, py);
        const float hood = std::hypot((at.x - 1.1f) / 1.2f, (at.y - 17.2f) / 1.8f);
        return mix(pale, rgb(kGloom), std::max(0.62f * ramp(1.3f, 0.3f, hood), 0.95f * ramp(13, 2, at.y)));
    });
}

// A gabled house on the bottom, its roof fallen in at one end. It takes the water's color, most at its foot.
void drownedHouse(const Piece& p, Canvas& c, const Mark& k) {
    const Frame f{k.x, k.y + 6, (roll(k, 5) - 0.5f) * 0.3f, roll(k, 4) < 0.5f ? -1.0f : 1.0f, k.size * 1.15f};
    const float wall = 6.5f + 2.5f * roll(k, 6), roof = 6.5f + 2 * roll(k, 7), high = (wall + roof) * f.size;
    const auto part = [&](const std::vector<Vec>& at, std::uint32_t color, float light) {
        sunk(p, c, at, 0.8f, 1.1f, 0, [&](float, float y, float) {
            const float up = std::clamp((k.y + 6 - y) / high, 0.0f, 1.0f);
            return mix(lit(rgb(color), light), rgb(kGloom), 0.62f + 0.34f * (1 - up));
        });
    };
    part({f.at(0, 0), f.at(0, wall), f.at(9.5f, wall), f.at(9.5f, 0)}, 0x9aa694, 0.74f);
    part({f.at(-7, 0), f.at(-7, wall), f.at(-3.5f, wall + roof), f.at(0, wall), f.at(0, 0)}, 0x9aa694, 1);
    const float gone = 5.5f + 4 * roll(k, 8); // the roof has fallen in beyond this
    part({f.at(-3.5f, wall + roof + 0.8f), f.at(gone, wall + roof + 0.4f), f.at(gone - 1.5f, wall + roof * 0.55f),
          f.at(gone + 1.2f, wall + 1), f.at(0.8f, wall - 0.8f)},
         0x5f7a77, 0.95f);
}

// Seldom, far below: a house of a drowned town, or someone standing there.
void cursedSeaMark(const Piece& p, Canvas& c, const Mark& k) {
    if (!leads(p, k, kCursedSea, 135)) return;
    if (roll(k, 0) < 0.6f)
        drownedHouse(p, c, k);
    else
        drownedOne(p, c, k);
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

// A drowned house in pen: its gable and roof, the water's lines across its foot.
void houseInk(const Piece& p, Canvas& c, const Mark& k) {
    const Frame f{k.x, k.y, (roll(k, 5) - 0.5f) * 0.5f, roll(k, 4) < 0.5f ? -1.0f : 1.0f, k.size};
    const auto pen = [&](Vec a, Vec b, float strong) {
        const Vec from = f.at(a.x, a.y), to = f.at(b.x, b.y);
        p.line(c, from.x, from.y, to.x, to.y, 1.1f, kInk, strong);
    };
    pen({-7, 1}, {-7, 6}, 0.5f);
    pen({0, 1}, {0, 6}, 0.5f);
    pen({8, 1}, {8, 6}, 0.5f);
    pen({-7.6f, 5.4f}, {-3.5f, 12}, 0.6f);
    pen({-3.5f, 12}, {0.6f, 5.4f}, 0.6f);
    pen({-3.5f, 12}, {5.6f, 12}, 0.6f);
    pen({5.6f, 12}, {9, 5.6f}, 0.6f);
    penWaves(p, c, k.x, k.y + 1, 12 * k.size, k.h, 0.5f);
}

void cursedSeaInk(const Piece& p, Canvas& c, const Mark& k) {
    if (leads(p, k, kCursedSea, 135))
        houseInk(p, c, k);
    else if (leads(p, k, kCursedSea, 62))
        penCurl(p, c, k);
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

// The painted light, 0 to 1: broad soft swirls, brightest along a few lines in them.
float glowAt(std::uint32_t seed, float x, float y) {
    const float bx = (noise(seed + 320, x / 105, y / 85) - 0.5f) * 130,
                by = (noise(seed + 321, x / 95, y / 105) - 0.5f) * 110;
    const float line = std::abs(noise(seed + 322, (x + bx) / 150, (y + by) / 78) - 0.5f) * 2;
    const float there = ramp(0.34f, 0.72f, noise(seed + 323, x / 125, y / 100));
    return there * (0.55f * ramp(0.80f, 0.0f, line) + 0.45f * ramp(0.16f, 0.0f, line));
}

Rgb glowingSeaGround(const Spot& s) {
    Rgb water = mix(rgb(0x152f4b), rgb(0x1e4461), ramp(0.25f, 0.75f, s.broad));
    const float glow = glowAt(s.seed, s.x, s.y) * ramp(0.4f, 0.85f, s.amount);
    water = mix(water, rgb(0x2c7a90), 0.75f * std::clamp(glow * 1.5f, 0.0f, 1.0f));
    water = mix(water, rgb(0x7fcabc), 0.55f * ramp(0.42f, 1.0f, glow));
    // Sparks: a point of light here and there, more of them in the drifts.
    constexpr float kGap = 9;
    const std::uint32_t h = hashOf(s.seed + 327, floorOf(s.x / kGap), floorOf(s.y / kGap));
    if (unitOf(h) < (0.03f + 0.42f * glow) * ramp(0.4f, 0.8f, s.amount)) {
        const float dx = s.x / kGap - std::floor(s.x / kGap) - 0.25f - 0.5f * unitOf(h >> 5),
                    dy = s.y / kGap - std::floor(s.y / kGap) - 0.25f - 0.5f * unitOf(h >> 16);
        const float far = std::sqrt(dx * dx + dy * dy) * kGap, size = 0.5f + 0.7f * unitOf(h >> 11);
        water = mix(water, rgb(0xc9f0df), 0.75f * std::clamp(size + 0.5f - far, 0.0f, 1.0f) + 0.2f * ramp(3, 0, far));
    }
    return mix(s.under, lit(water, 1 + s.fine * 0.03f), waterOver(s.sea));
}

// The drifts in dots, close together where they shine most.
float glowingSeaTexture(std::uint32_t seed, float x, float y) {
    const float glow = 0.6f * driftAt(seed, x, y) + 0.12f;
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
    if (!leads(p, k, kGlowingSea, 46)) return; // a point of light
    const float r = (2.6f + 1.6f * roll(k, 1)) * k.size;
    for (int i = 0; i < 8; ++i) {
        const float turn = kPi * static_cast<float>(i) / 4, far = i & 1 ? r * 0.7f : r * 1.25f;
        p.line(c, k.x + std::cos(turn) * r * 0.45f, k.y + std::sin(turn) * r * 0.45f, k.x + std::cos(turn) * far,
               k.y + std::sin(turn) * far, 1.0f, kInk, 0.65f);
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
    return mix(s.under, lit(water, 1 + s.fine * 0.03f), waterOver(s.sea));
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

const Art kCursedSea = [] {
    Art a;
    a.ground = cursedSeaGround;
    a.border = seaBorder;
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
    a.border = seaBorder;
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
    a.border = seaBorder;
    a.mark = boilingSeaMark;
    a.spacing = {24.0f, 0.8f};
    a.tint = 0xa9b0a0;
    a.ink = boilingSeaInk;
    a.inkSpacing = {25.0f, 0.85f};
    a.room = 18;
    return a;
}();

} // namespace dnd::paint
