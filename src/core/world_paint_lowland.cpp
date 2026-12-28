// Terrains of the lowlands and coasts, in both looks.
#include "core/world_paint_art.h"

namespace dnd::paint {

namespace {

using Mark = Piece::Mark;

float roll(const Mark& k, int which) { return Piece::rollOf(k.h, which); }

// Pen strokes on parchment around a little picture's foot.
struct Pen {
    const Piece& p;
    Canvas& c;
    float x, y;
    void operator()(float x0, float y0, float x1, float y1, float a = 0.9f) const {
        p.line(c, x + x0, y + y0, x + x1, y + y1, 1.25f, kInk, a);
    }
    // Part of an oval; the angles go clockwise from the right.
    void arc(float cx, float cy, float rx, float ry, float from, float to, float a = 0.9f) const {
        constexpr int kParts = 8;
        for (int i = 0; i < kParts; ++i) {
            const float s = from + (to - from) * static_cast<float>(i) / kParts, t = s + (to - from) / kParts;
            (*this)(cx + rx * std::cos(s), cy + ry * std::sin(s), cx + rx * std::cos(t), cy + ry * std::sin(t), a);
        }
    }
    // The parchment's tone under it, so what's behind doesn't show through.
    void paper(float cx, float cy, float rx, float ry, std::uint32_t color) const {
        p.oval(c, x + cx, y + cy, rx, ry, color, 1);
    }
    void tuft(float at, float high) const {
        (*this)(at, 0, at + 0.3f, -high);
        (*this)(at - 1.8f, 0, at - 3.4f, -high * 0.68f);
        (*this)(at + 1.8f, 0, at + 3.6f, -high * 0.72f);
    }
};
constexpr float kHalfTurn = 3.14159f;

// ---- Flower meadow

// A drift of flowers: how thick they stand at a place, and which they are.
enum class Flower { Daisy, Poppy, Lupin, Buttercup };
struct Drift {
    float there = 0;
    Flower kind = Flower::Daisy;
};
Drift driftAt(std::uint32_t seed, float x, float y, float amount) {
    const float bend = noise(seed + 300, x / 34, y / 26) - 0.5f;
    const Cells patch = cells(seed + 301, (x + 44 * bend) / 88, (y - 30 * bend) / 60);
    const float thick = noise(seed + 302, (x + y * 0.5f) / 40, (y - x * 0.3f) / 25) + 0.35f * bend +
                        0.22f * ramp(0.97f, 0.75f, amount); // so that a small patch has some too
    return {ramp(0.40f, 0.52f, thick) * ramp(0.03f, 0.12f, patch.edge) * ramp(0.42f, 0.6f, amount),
            static_cast<Flower>(patch.id >> 9 & 3)};
}

Rgb flowerMeadowGround(const Spot& s) {
    const float stroke = noise(s.seed + 303, (s.x + s.y * 0.3f) / 9, s.y / 4) - 0.5f;
    return lit(s.base(0x84a952, 0xa3c168, 0.08f), 1 + stroke * 0.07f);
}

// One flower standing on (x, y): a crisp head lit from the top left over a little dark green.
void flower(const Piece& p, Canvas& c, float x, float y, float s, Flower kind, std::uint32_t h) {
    if (p.m_.above) { // only its head
        const float a = Piece::rollOf(h, 1), b = Piece::rollOf(h, 2);
        const auto petals = [&](float r, int n, std::uint32_t color, std::uint32_t dark) {
            p.oval(c, x + 0.7f, y + 0.8f, r + 0.6f, r + 0.6f, dark, 0.8f);
            for (int i = 0; i < n; ++i) {
                const float turn = kHalfTurn * 2 * (static_cast<float>(i) + a) / static_cast<float>(n);
                p.oval(c, x + std::cos(turn) * r * 0.55f, y + std::sin(turn) * r * 0.55f, r * 0.52f, r * 0.52f,
                       shade(color, 1.05 - 0.10 * (std::cos(turn) + std::sin(turn))), 1);
            }
        };
        const float r = (2.4f + 0.7f * b) * s;
        if (kind == Flower::Lupin) {
            petals(r * 1.1f, 7, 0x8d80b8, 0x3f4a34);
            p.oval(c, x, y, r * 0.55f, r * 0.55f, 0xb0a4d4, 1);
        } else if (kind == Flower::Daisy) {
            petals(r, 6, 0xf1eedc, 0x54603a);
            p.oval(c, x, y, r * 0.38f, r * 0.38f, 0xd9a83c, 1);
        } else if (kind == Flower::Poppy) {
            petals(r, 4, 0xc4503e, 0x4c2a1e);
            p.oval(c, x, y, r * 0.30f, r * 0.30f, 0x4a2220, 0.9f);
        } else {
            petals(r * 0.85f, 5, 0xe4c04c, 0x5d5a2a);
            p.oval(c, x, y, r * 0.28f, r * 0.28f, 0xf3d674, 1);
        }
        return;
    }
    const float a = Piece::rollOf(h, 1), b = Piece::rollOf(h, 2), high = (3.4f + 2.4f * a) * s, hy = y - high;
    const float light = 0.94f + 0.12f * b;
    p.oval(c, x + 0.8f, y - 0.6f, 3.2f * s, 1.9f * s, 0x3a5526, 0.75f, true);
    p.line(c, x + (b - 0.5f) * 1.4f, y, x, hy, 1.0f, 0x456029, 0.9f);
    if (kind == Flower::Lupin) { // a spike of blossom, narrower to its tip
        const float top = y - (8.5f + 4 * a) * s, foot = y - 1.8f * s;
        p.shaded(c, x - 3, top - 1, x + 3, foot + 1, 0x8d80b8, [&](float px, float py) {
            const float up = (foot - py) / (foot - top), dx = px - x;
            const float w = 2.1f * s * std::sqrt(std::clamp(1.04f - up, 0.0f, 1.0f));
            const float inside = std::min({w - std::abs(dx), foot + 0.5f - py, py - top + 0.3f});
            const float ring = 0.10f * std::sin((foot - py) * 2.1f); // blossoms in rings
            return std::pair{std::clamp(inside + 0.5f, 0.0f, 1.0f),
                             light * (1.08f - 0.16f * dx / s + ring) * (0.72f + 0.28f * ramp(-0.2f, 0.9f, inside))};
        });
        return;
    }
    const auto head = [&](float w, float tall, std::uint32_t color, std::uint32_t dark) {
        p.oval(c, x + 0.3f, hy + 0.55f, w + 0.35f, tall + 0.35f, dark, 0.9f); // its shaded side
        p.oval(c, x, hy, w, tall, shade(color, light), 1);
    };
    if (kind == Flower::Daisy) {
        const float w = (2.5f + 0.5f * b) * s;
        head(w, w * 0.74f, 0xf1eedc, 0x77805a);
        p.oval(c, x, hy - 0.1f, w * 0.42f, w * 0.36f, 0xd9a83c, 1);
    } else if (kind == Flower::Poppy) {
        const float w = (2.6f + 0.6f * b) * s;
        head(w, w * 0.80f, 0xc4503e, 0x6b2a22);
        p.oval(c, x - w * 0.3f, hy - w * 0.32f, w * 0.5f, w * 0.3f, 0xdb7560, 0.9f);
        p.oval(c, x + 0.2f, hy + 0.2f, w * 0.28f, w * 0.24f, 0x4a2220, 0.9f);
    } else {
        const float w = (2.0f + 0.5f * b) * s;
        head(w, w * 0.84f, 0xe4c04c, 0x7d6c30);
        p.oval(c, x - w * 0.25f, hy - w * 0.3f, w * 0.5f, w * 0.34f, 0xf3d674, 0.9f);
    }
}

void flowerMeadowMark(const Piece& p, Canvas& c, const Mark& k) {
    if (k.size < 0.7f) return;
    const float kind = roll(k, 1), a = roll(k, 2), b = roll(k, 3), x = k.x, y = k.y;
    const float s = 0.75f + 0.25f * k.size;
    const Drift d = driftAt(p.m_.seed, x, y, p.amountAt(k.ground, x, y));
    if (roll(k, 4) < d.there || (d.there < 0.1f && a < 0.5f && p.aloneIn(k))) {
        // Two, the nearer one last, lying any way to each other so that no lines come of it.
        const float turn = kHalfTurn * roll(k, 5), out = 1.9f + 0.9f * roll(k, 6);
        const float dx = out * 1.2f * std::cos(turn), dy = out * std::sin(turn);
        flower(p, c, x - dx, y - dy, s, d.kind, k.h + 1);
        flower(p, c, x + dx, y + dy, s, d.kind, k.h + 2);
        return;
    }
    if (d.there > 0.1f) return;
    if (kind < 0.07f) { // a loose one
        flower(p, c, x, y, s, d.kind, k.h);
    } else if (kind < 0.078f) {
        const std::uint32_t leaf = p.leafOf(k, 0x557433, 0x748c3d, 0x9a913f);
        p.bush(c, x, y, (5.4f + 2.2f * a) * s, leaf, k.h);
        if (b > 0.4f) p.bush(c, x + 8.0f * s, y + 1.8f, (3.8f + 1.4f * b) * s, shade(leaf, 1.05), k.h + 5);
    } else if (kind < 0.14f) { // tall grass
        const int count = 5 + static_cast<int>(a * 3.9f);
        const float wide = static_cast<float>(count) * 0.5f, high = (6 + 3.5f * b) * s;
        p.oval(c, x + 1, y + 0.4f, wide + 2, 1.7f, 0x1c2410, 0.32f, true);
        p.blades(c, x + 0.6f, y + 0.2f, count, wide, high, 3.0f, 0x47622b, 0.75f, k.h);
        p.blades(c, x, y, count - 1, wide * 0.8f, high * 0.92f, 2.6f, 0xafc270, 0.75f, k.h + 1);
    }
}

void flowerMeadowInk(const Piece& p, Canvas& c, const Mark& k) {
    const Pen pen{p, c, k.x, k.y};
    const float u = roll(k, 1), v = roll(k, 2);
    if (u < 0.34f) {
        pen.tuft(0, 5 + 2 * v);
        return;
    }
    // One to three flowers: a stem with a leaf, and petals around an open middle.
    const int count = u < 0.55f ? 1 : u < 0.8f ? 2 : 3;
    for (int i = 0; i < count; ++i) {
        const float x = (static_cast<float>(i) - 0.5f * static_cast<float>(count - 1)) * 7.5f;
        const float high = 8 + 4 * roll(k, 10 + i), lean = x * 0.22f, r = 1.7f;
        pen(x * 0.55f, 0, x + lean, -high + r);
        pen(x * 0.7f, -high * 0.3f, x * 0.7f + (i & 1 ? 2.6f : -2.6f), -high * 0.52f, 0.7f);
        for (int n = 0; n < 5; ++n) {
            const float turn = 6.28318f * (static_cast<float>(n) + 0.25f) / 5;
            const float px = x + lean + 2.1f * std::cos(turn), py = -high + 1.9f * std::sin(turn);
            p.oval(c, k.x + px, k.y + py, r + 0.75f, r + 0.75f, kInk, 0.85f);
        }
        for (int n = 0; n < 5; ++n) {
            const float turn = 6.28318f * (static_cast<float>(n) + 0.25f) / 5;
            pen.paper(x + lean + 2.1f * std::cos(turn), -high + 1.9f * std::sin(turn), r - 0.2f, r - 0.2f, 0xe9dfb8);
        }
        pen.paper(x + lean, -high, 0.9f, 0.9f, kInk);
    }
}

// ---- Beach and dunes

// Pale sand, lit and shaded in wide soft stretches; the dunes are little pictures.
Rgb beachGround(const Spot& s) {
    const float lie = relief(s.seed + 310, s.x / 66, s.y / 36, 0.22f);
    return lit(s.base(0xdccca2, 0xebdfbf, 0.035f), 1 + lie * 0.2f);
}

void duneGrass(const Piece& p, Canvas& c, float x, float y, float s, std::uint32_t h) {
    const int count = 5 + static_cast<int>(h >> 7 & 3);
    const float wide = 2.6f * s, high = (6.0f + 2.5f * Piece::rollOf(h, 2)) * s;
    p.oval(c, x + 1.2f, y + 0.3f, wide + 2.5f, 1.6f, 0x4a3c1a, 0.32f, true);
    p.blades(c, x + 0.6f, y + 0.2f, count, wide, high, 3.4f * s, 0x55602f, 0.8f, h);
    p.blades(c, x, y, count, wide * 0.8f, high * 0.95f, 3.2f * s, 0xa3a566, 0.85f, h + 1);
}

// A low dune: a long soft back, its right end in shade, with grass growing along its top.
void grassyDune(const Piece& p, Canvas& c, float x, float y, float W, float H, std::uint32_t h) {
    if (p.m_.above) {
        p.topDune(c, x, y, W * 0.8f, 0xf2e8cc, 0xa48b5c, h);
        const int tufts = Piece::rollOf(h, 23) < 0.25f ? 0 : 2 + static_cast<int>(W / 9);
        for (int i = 0; i < tufts; ++i)
            duneGrass(p, c, x + (Piece::rollOf(h, 30 + i) - 0.65f) * W, y + (Piece::rollOf(h, 40 + i) - 0.65f) * W,
                      0.6f + 0.5f * Piece::rollOf(h, 50 + i), hashOf(h, i, 311));
        return;
    }
    const float top = -0.25f + 0.5f * Piece::rollOf(h, 21), way = Piece::rollOf(h, 22) < 0.5f ? -1.0f : 1.0f;
    const auto stands = [&](float px) {
        const float s = (px - x) / W, e = std::min(1.0f, s < top ? (top - s) / (1 + top) : (s - top) / (1 - top));
        const float round = 1 - e * e;
        return H * round * std::sqrt(round) + (noise(h, px / 8, 1) - 0.5f) * 1.2f * round;
    };
    p.oval(c, x + W * 0.3f, y, W * 0.95f, W * 0.14f, 0x6b5530, 0.26f, true);
    p.shaded(c, x - W, y - H - 2, x + W, y + 4, 0xe3d5ae, [&](float px, float py) {
        const float s = (px - x) / W, up = y - py, inside = stands(px) - up;
        if (std::abs(s) >= 1 || inside < -0.5f) return std::pair{0.0f, 0.0f};
        const float ends = ramp(1.0f, 0.72f, std::abs(s)); // its outline runs out into the sand
        const float cover = std::clamp(inside + 0.5f, 0.0f, 1.0f) * ends * ramp(-3, 3, up + 1.5f * (1 - s * s));
        const float light = 1.07f - 0.24f * ramp(top - 0.1f, 0.75f, s + 0.3f * (1 - up / H));
        return std::pair{cover, 0.56f + (light - 0.56f) * ramp(0.2f, 1.4f, inside)};
    });
    for (int i = 0; i < 2; ++i) { // ripples the wind has drawn on it
        const float deep = H * (0.34f + 0.26f * static_cast<float>(i)), step = W * 0.09f;
        float at = x + W * (-0.55f + 0.2f * static_cast<float>(i) + 0.2f * Piece::rollOf(h, 60 + i));
        for (int part = 0; part < 5; ++part, at += step)
            if (stands(at) > deep && stands(at + step) > deep)
                p.line(c, at, y - stands(at) + deep, at + step, y - stands(at + step) + deep, 0.9f, 0xa48b5c, 0.45f);
    }
    if (Piece::rollOf(h, 23) < 0.25f) return; // a bare one
    const int count = 1 + static_cast<int>(W / 11 + Piece::rollOf(h, 24) * 1.5f);
    for (int i = 0; i < count; ++i) {
        const float s = top + way * (0.62f * static_cast<float>(i) / static_cast<float>(count) - 0.2f) +
                        0.08f * (Piece::rollOf(h, 30 + i) - 0.5f);
        const float px = x + W * std::clamp(s, -0.7f, 0.7f);
        duneGrass(p, c, px, y - stands(px) + 0.8f + 1.6f * Piece::rollOf(h, 40 + i),
                  0.55f + 0.5f * Piece::rollOf(h, 50 + i), hashOf(h, i, 311));
    }
}

// A palm bent by the wind: its stem leans far out and rises again, its fronds hang in arcs.
void leaningPalm(const Piece& p, Canvas& c, const Mark& k, float lean, float high) {
    if (p.m_.above)
        return p.palmCrown(c, k.x + lean * 0.5f, k.y - high * 0.2f, (9.5f + high * 0.08f) * k.size,
                           p.leafOf(k, 0x5f7a37, 0x809144, 0xa9964a), k.h);
    const float s = k.size, tx = k.x + lean, ty = k.y - high;
    const std::uint32_t leaf = p.leafOf(k, 0x5f7a37, 0x809144, 0xa9964a);
    p.dryShadow(c, k.x, k.y, 5 * s);
    p.oval(c, k.x + lean * 0.6f + 3, k.y + 1, 8 * s, 2.2f, 0x3a2a18, 0.22f, true);
    for (int pass = 0; pass < 2; ++pass) { // the dark edge, then the wood
        float ox = k.x, oy = k.y;
        for (int i = 1; i <= 6; ++i) {
            const float t = static_cast<float>(i) / 6, x = k.x + lean * t * (1.6f - 0.6f * t),
                        y = k.y - high * t * (0.75f + 0.25f * t);
            p.line(c, ox, oy, x, y, (pass == 0 ? 3.4f : 1.9f) - 0.6f * t, pass == 0 ? 0x2c2114 : 0x94784f, 1);
            ox = x;
            oy = y;
        }
    }
    constexpr int kFronds = 9;
    for (int pass = 0; pass < 2; ++pass)
        for (int i = 0; i < kFronds; ++i) {
            // From the back ones to the front, left and right in turn.
            const float turn =
                3.3f + 5.9f * static_cast<float>(i * 4 % kFronds) / (kFronds - 1) + 0.35f * (roll(k, 20 + i) - 0.5f);
            const float out = std::cos(turn), len = (7.6f + 2.6f * roll(k, 30 + i)) * s,
                        rise = 0.5f - 0.75f * std::sin(turn);
            const std::uint32_t color = pass == 0 ? shade(leaf, 0.36) : shade(leaf, 1.06 - 0.26 * out);
            float ox = tx, oy = ty;
            for (int n = 1; n <= 4; ++n) {
                const float t = static_cast<float>(n) / 4;
                const float x = tx + out * len * t * (1.15f - 0.15f * t),
                            y = ty - len * (0.75f * rise * t - 0.85f * t * t);
                p.line(c, ox, oy, x, y, (pass == 0 ? 3.7f : 2.3f) - 1.5f * t, color, 1);
                ox = x;
                oy = y;
            }
        }
}

// The stump of a drowned tree, its roots in the air.
void rootStump(const Piece& p, Canvas& c, const Mark& k) {
    const float x = k.x, y = k.y, s = k.size, way = roll(k, 4) < 0.5f ? -1.0f : 1.0f;
    p.oval(c, x + 2, y + 1, 9 * s, 2.4f, 0x3a2a18, 0.4f, true);
    for (int pass = 0; pass < 2; ++pass) {
        const std::uint32_t wood = pass == 0 ? 0x43372a : 0xb3a386;
        const float more = pass == 0 ? 1.4f : 0, hx = x + way * 3 * s, hy = y - 4 * s;
        p.line(c, x - way * 8 * s, y - 0.5f, hx, hy, 3.0f * s + more, wood, 1);
        for (int i = 0; i < 5; ++i) {
            const float turn = -1.9f + 0.85f * static_cast<float>(i) + 0.4f * roll(k, 30 + i),
                        len = (4 + 3 * roll(k, 40 + i)) * s;
            const float mx = hx + way * std::cos(turn) * len * 0.6f, my = hy + std::sin(turn) * len * 0.6f;
            const float ex = mx + way * std::cos(turn + 0.7f) * len * 0.5f,
                        ey = std::min(y + 1, my + std::sin(turn + 0.7f) * len * 0.5f);
            p.line(c, hx, hy, mx, my, 1.5f + more, wood, 1);
            p.line(c, mx, my, ex, ey, 0.7f + more, wood, 1);
        }
    }
    p.line(c, x - way * 7 * s, y - 1.4f, x + way * 2 * s, y - 4.6f * s, 0.8f, 0xd8ccb0, 0.85f);
}

// A bleached log with a stub or two, washed up on the sand.
void driftwood(const Piece& p, Canvas& c, const Mark& k) {
    const float len = (5.5f + 4 * roll(k, 2)) * k.size, rise = (roll(k, 3) - 0.5f) * 4.5f, x = k.x, y = k.y;
    const float way = roll(k, 4) < 0.5f ? -1.0f : 1.0f;
    p.oval(c, x + 1.5f, y + 1.4f, len + 2, 2.2f, 0x3a2a18, 0.38f, true);
    for (int pass = 0; pass < 2; ++pass) {
        const std::uint32_t wood = pass == 0 ? 0x43372a : 0xb3a386;
        const float more = pass == 0 ? 1.4f : 0;
        p.line(c, x - len, y + rise, x, y - 0.8f, 2.0f + more, wood, 1);
        p.line(c, x, y - 0.8f, x + len, y - rise, 1.4f + more, wood, 1);
        p.line(c, x + way * len * 0.35f, y - 0.8f, x + way * len * 0.6f, y - 5 * k.size, 0.7f + more, wood, 1);
        p.line(c, x - way * len * 0.3f, y - 0.6f, x - way * len * 0.7f, y - 3.4f * k.size, 0.6f + more, wood, 1);
    }
    p.line(c, x - len * 0.9f, y + rise * 0.9f - 0.6f, x, y - 1.4f, 0.7f, 0xd4c7aa, 0.8f);
}

// A fan shell, a little longer than the pebbles are wide so it can be told from them.
void shell(const Piece& p, Canvas& c, float x, float y, float r, std::uint32_t color) {
    p.dryShadow(c, x, y, r);
    p.shaded(c, x - r - 1, y - r * 1.3f - 1, x + r + 1, y + 2, color, [&](float px, float py) {
        const float dx = px - x, up = y + 0.6f - py, d = std::sqrt(dx * dx + up * up), turn = std::atan2(dx, up);
        const float inside = std::min({r * 1.25f - d, up + 0.4f, (1.25f - std::abs(turn)) * d + 0.6f});
        const float rib = std::abs(std::sin(turn * 5.5f)); // ribs fan out from the hinge
        const float light = 1.10f - 0.16f * dx / r - 0.22f * ramp(0.35f, 0.0f, rib);
        return std::pair{std::clamp(inside + 0.5f, 0.0f, 1.0f), 0.46f + (light - 0.46f) * ramp(0.1f, 1.1f, inside)};
    });
}

void beachMark(const Piece& p, Canvas& c, const Mark& k) {
    const float kind = roll(k, 1), a = roll(k, 2), b = roll(k, 3), x = k.x, y = k.y, s = k.size;
    const float coast = p.coastAt(x, y);
    if (coast < 17 && roll(k, 8) < 0.75f) { // where the last wave ran up: wet sand with a clear edge
        const float r = 20 + 12 * roll(k, 9), high = 7.5f + 5 * roll(k, 10);
        const auto up = [&](float px, float py) { // how far up the beach from its edge, in pixels
            const float t = std::min(1.0f, std::hypot(px - x, py - y) / r);
            return p.coastAt(px, py) - high * (1 - t * t);
        };
        p.shape(c, x - r, y - r, x + r, y + r, 0xb39d72, [&](float px, float py) {
            const float d = up(px, py);
            if (d > 1 || std::hypot(px - x, py - y) > r) return 0.0f;
            return ramp(1.0f, 3.0f, p.coastAt(px, py)) *
                   (0.34f * std::clamp(0.5f - d, 0.0f, 1.0f) + 0.3f * ramp(1.0f, 0.2f, std::abs(d)));
        });
    }
    if (coast < 13) return;
    if (coast > 24 && s > 0.8f && (kind < 0.26f || p.aloneIn(k))) {
        const float W = (13 + 20 * a * a) * s;
        grassyDune(p, c, x, y, W, W * (0.27f + 0.09f * b), k.h);
    } else if (kind < 0.44f) {
        duneGrass(p, c, x, y, (0.8f + 0.4f * a) * s, k.h);
        if (b > 0.4f) duneGrass(p, c, x + 6 * s, y + 2, (0.6f + 0.3f * b) * s, k.h + 3);
    } else if (kind < 0.56f) {
        if (s < 0.8f) return;
        const float way = b < 0.5f ? -1.0f : 1.0f, high = (13 + 10 * a) * s;
        if (roll(k, 5) < 0.35f) { // two from one foot, a short one leaning the other way
            Mark other = k;
            other.h = k.h + 7;
            leaningPalm(p, c, other, -way * (6 + 4 * a) * s, high * 0.62f);
        }
        leaningPalm(p, c, k, way * (3 + 9 * roll(k, 4)) * s, high);
    } else if (kind < 0.64f) {
        if (s < 0.75f) return;
        if (roll(k, 5) < 0.4f)
            rootStump(p, c, k);
        else
            driftwood(p, c, k);
    } else if (kind < 0.76f) {
        shell(p, c, x, y, (2.4f + 0.9f * a) * s, b < 0.5f ? 0xe6cfbb : 0xefe4cc);
        if (a > 0.5f) p.dryStone(c, x + 6 * s, y + 1.5f, 1.8f * s, 1.5f * s, 0xa99f8c, k.h);
    } else if (kind < 0.86f) {
        const float w = (2.2f + 1.8f * a) * s;
        if (a > 0.55f) p.dryStone(c, x - w * 0.9f, y - 1.5f, w * 0.8f, w * 0.95f, 0xb3a78f, k.h + 2);
        p.dryStone(c, x, y, w, w * 0.7f, 0xb5a990, k.h);
        if (b > 0.4f) p.dryStone(c, x + w * 1.5f, y + 1.2f, w * 0.6f, w * 0.45f, 0xb5a98f, k.h + 1);
    }
}

void beachInk(const Piece& p, Canvas& c, const Mark& k) {
    const Pen pen{p, c, k.x, k.y};
    const float u = roll(k, 1) < 0.5f && p.aloneIn(k) ? 0.2f : roll(k, 1), v = roll(k, 2), s = k.size;
    if (u < 0.10f) { // a palm
        const float way = v < 0.5f ? -1.0f : 1.0f, high = (14 + 4 * roll(k, 3)) * s, lean = way * 5;
        for (const float w : {-0.9f, 0.9f}) {
            pen(w, 0, lean * 0.65f + w * 0.8f, -high * 0.5f);
            pen(lean * 0.65f + w * 0.8f, -high * 0.5f, lean + w * 0.5f, -high);
        }
        for (int i = 0; i < 6; ++i) {
            const float turn = kHalfTurn * (0.98f + 1.04f * static_cast<float>(i) / 5), out = std::cos(turn),
                        up = std::sin(turn);
            const float mx = lean + out * 5.4f * s, my = -high + (up * 6.0f - 0.6f) * s;
            pen(lean, -high, mx, my);
            pen(mx, my, lean + out * 10.0f * s, -high + (up * 6.0f + 4.4f) * s, 0.8f);
        }
    } else if (u < 0.24f) { // a dune with grass on it
        const float r = 10 + 5 * v;
        pen.arc(0, 0, r, 3.8f, kHalfTurn, 2 * kHalfTurn, 0.7f);
        p.line(c, k.x + r * 0.5f, k.y - 1.6f, k.x + r * 0.66f, k.y - 0.2f, 1.1f, kInk, 0.5f);
        const Pen top{p, c, k.x - r * 0.15f, k.y - 3.4f};
        top.tuft(0, 5.5f);
        if (v > 0.5f) Pen{p, c, k.x + r * 0.42f, k.y - 2.8f}.tuft(0, 4);
    } else if (u < 0.28f) { // a shell
        pen.arc(0, 0, 3.2f, 3.6f, kHalfTurn * 1.05f, kHalfTurn * 1.95f, 0.8f);
        for (int i = -1; i <= 1; ++i) pen(0, 1.4f, static_cast<float>(i) * 2.9f, i == 0 ? -3.4f : -1.2f, 0.6f);
    } else {
        p.oval(c, k.x, k.y, 0.9f, 0.9f, kInk, 0.55f);
    }
}

// ---- Mangrove

// How far a place is inside the mangrove's water, in pixels, under 0 on mud. Toward the border it dries up.
float mangroveWater(std::uint32_t seed, float x, float y, float amount) {
    if (amount < 0.36f) return -30;
    const float bend = noise(seed + 320, x / 29, y / 24) - 0.5f;
    const float wx = x + 22 * bend, wy = y * 1.5f - 20 * bend;          // flatter than wide, as seen from the side
    const float tx = wx * 0.8f + wy * 0.6f, ty = wy * 0.8f - wx * 0.6f; // turned, or the islands come out square
    return (noise(seed + 321, tx / 36, ty / 36) - 0.36f) * 30 + (noise(seed + 323, x / 13, y / 9) - 0.5f) * 7 -
           20 * ramp(0.86f, 0.36f, amount);
}

Rgb mangroveGround(const Spot& s) {
    const float moss = noise(s.seed + 322, (s.x + s.y * 0.3f) / 12, s.y / 5) - 0.5f;
    const Rgb damp = s.base(0x5c7741, 0x6d8849, 0.08f), mud = s.base(0x555b39, 0x666c45, 0.10f);
    Rgb ground = lit(mix(damp, mud, ramp(0.4f, 0.85f, s.amount)), 1 + moss * 0.14f);
    const float in = mangroveWater(s.seed, s.x, s.y, s.amount);
    ground = lit(ground, 1 - 0.18f * ramp(-7, -1, in));
    if (in < -1.4f) return ground;
    // Shallow and murky: the mud shows through near the banks, and the bottom falls away in clear steps.
    Rgb water = mix(rgb(0x6b7350), rgb(0x55694c), ramp(1.6f, 2.4f, in + 1.5f * moss));
    water = mix(water, rgb(0x3f5a46), ramp(4.4f, 5.4f, in + 2 * moss));
    water = lit(water, 0.95f + 0.12f * s.broad);
    if (in > 1) { // light winding over the bottom
        const float sway = 18 * moss;
        const float net = std::abs(noise(s.seed + 324, (s.x + sway) / 20, (s.y - sway * 0.5f) / 9) - 0.5f);
        water = mix(water, rgb(0xa9bd90), 0.15f * ramp(0.07f, 0, net));
    }
    ground = mix(ground, rgb(0x30371f), 0.75f * ramp(-1.4f, -0.3f, in));
    return mix(ground, water, ramp(0.0f, 1.2f, in));
}

// Its water is whole where it is, never half see-through.
float mangroveBorder(const Piece& p, float amount, float w, float x, float y) {
    if (amount >= 0.99f) return w;
    return w + ramp(-1.8f, -0.6f, mangroveWater(p.m_.seed, x, y, amount));
}

// Roots that arch out from a stem at `knee` over (x, y) and down into the water, half of them behind.
void stiltRoots(const Piece& p, Canvas& c, const Mark& k, float x, float y, float knee, float spread, int count) {
    for (int pass = 0; pass < 2; ++pass)
        for (int i = 0; i < count; ++i) {
            const float t =
                2 * (static_cast<float>(i) + 0.7f * (roll(k, 20 + i) - 0.5f)) / static_cast<float>(count - 1) - 1;
            const float x0 = x + t * 1.2f, x1 = x + t * spread, y1 = y + (i & 1 ? 1.8f : -0.4f);
            const float top = y - knee * (1 - 0.30f * std::abs(t) * (0.6f + 0.8f * roll(k, 30 + i)));
            const std::uint32_t wood = pass == 0 ? 0x231c12 : t < 0.2f ? 0x857a5c : 0x695f46;
            float ox = x0, oy = top;
            for (int n = 1; n <= 5; ++n) { // a quarter of an arch
                const float turn = kHalfTurn / 2 * static_cast<float>(n) / 5;
                const float px = x0 + (x1 - x0) * std::sin(turn), py = y1 + (top - y1) * std::cos(turn);
                p.line(c, ox, oy, px, py, pass == 0 ? 2.5f : 1.1f, wood, 1);
                ox = px;
                oy = py;
            }
        }
}

// A stem or bough, the dark edge first.
void bough(const Piece& p, Canvas& c, float x0, float y0, float x1, float y1, float wide) {
    p.line(c, x0, y0, x1, y1, wide + 1.5f, 0x231c12, 1);
    p.line(c, x0 - 0.2f, y0, x1 - 0.2f, y1, wide, 0x7a6d50, 1);
}

// A mangrove, standing on its roots. No two alike: a wide low roof, a tall one with a crown on each stem, one that
// leans out and lets roots down from its bough, or a slender young one.
void mangroveTree(const Piece& p, Canvas& c, const Mark& k, bool wet) {
    if (p.m_.above) { // its roots reach out from under the crown
        const float r = (8.0f + 4.0f * roll(k, 2)) * k.size;
        const int roots = 9;
        p.crownShadow(c, k.x, k.y, r * 1.15f);
        for (int pass = 0; pass < 2; ++pass)
            for (int i = 0; i < roots; ++i) {
                const float turn = kHalfTurn * 2 * (static_cast<float>(i) + 0.7f * roll(k, 60 + i)) / roots;
                const float len = r * (1.12f + 0.30f * roll(k, 70 + i)), bend = turn + 0.5f * (roll(k, 80 + i) - 0.5f);
                p.line(c, k.x + std::cos(turn) * r * 0.5f, k.y + std::sin(turn) * r * 0.5f, k.x + std::cos(bend) * len,
                       k.y + std::sin(bend) * len, pass == 0 ? 2.8f : 1.4f, pass == 0 ? 0x1f1a12 : 0x8a7a5c, 1);
            }
        return p.crown(c, k.x, k.y, r, p.leafOf(k, 0x36553a, 0x4f6d40, 0x7c8045), k.h);
    }
    const float a = roll(k, 2), b = roll(k, 3), s = k.size, x = k.x, y = k.y, kind = roll(k, 14);
    const float way = b < 0.5f ? -1.0f : 1.0f;
    const std::uint32_t leaf = p.leafOf(k, 0x36553a, 0x4f6d40, 0x7c8045);
    const auto leaves = [&](float cx, float cy, float rx, float ry, float light, std::uint32_t salt, float egg = 0) {
        p.foliage(c, cx, cy, rx, ry, shade(leaf, light), k.h + salt, 0.34f, egg);
    };
    float spread = 0;
    const auto foot = [&](float knee, float reach, int count) {
        spread = reach;
        p.oval(c, x + reach * 0.35f, y + 0.8f, reach * 1.5f, reach * 0.42f, 0x121d14, 0.55f, true);
        stiltRoots(p, c, k, x, y, knee, reach, count);
    };
    if (kind < 0.40f) { // a roof
        const float rx = (7.5f + 5.5f * a) * s, knee = (5.0f + 2.5f * b + 0.22f * rx) * s, mid = y - knee - rx * 0.5f;
        foot(knee, rx * (0.72f + 0.3f * b), 6 + static_cast<int>(a * 2.9f));
        bough(p, c, x, y - knee + 1.5f, x, y - knee - 3 * s, 2.1f * s);
        leaves(x + way * rx * 0.66f, mid + rx * 0.12f, rx * 0.62f, rx * 0.38f, 0.9f, 1);
        leaves(x - way * rx * 0.72f, mid + rx * 0.04f, rx * 0.58f, rx * 0.36f, 0.95f, 2);
        leaves(x - way * rx * 0.05f, mid - rx * 0.14f, rx * 0.86f, rx * 0.46f, 1.05f, 3);
    } else if (kind < 0.66f) { // tall, a crown on each stem
        const float knee = (7.5f + 2.5f * a) * s, high = (17 + 7 * b) * s, r = (4.6f + 1.8f * a) * s;
        foot(knee, (6.5f + 2.5f * a) * s, 6);
        const float fork = y - knee - 2 * s, side = x + way * (6.5f + 2 * a) * s;
        bough(p, c, x, y - knee + 1, x - way * 1.2f * s, y - high, 2.0f * s);
        bough(p, c, x, fork + 1, side, y - high * 0.72f, 1.4f * s);
        leaves(side, y - high * 0.74f, r * 0.95f, r * 0.68f, 0.93f, 1);
        leaves(x - way * 4.6f * s, y - high * 0.86f, r * 0.8f, r * 0.6f, 0.97f, 2);
        leaves(x - way * 0.6f * s, y - high - r * 0.35f, r * 1.05f, r * 0.85f, 1.05f, 3);
    } else if (kind < 0.86f) { // leaning out over the water
        const float knee = (6 + 2 * b) * s, len = (12 + 5 * a) * s, high = knee + (7 + 3 * b) * s;
        foot(knee, (6 + 2 * a) * s, 5);
        const float mx = x + way * len * 0.5f, my = y - high * 0.86f, ex = x + way * len, ey = y - high;
        for (int i = 0; i < 2; ++i) { // roots on their way down
            const float t = 0.55f + (0.2f + 0.15f * b) * static_cast<float>(i), px = x + way * len * t;
            const float end = y + 1.5f - (roll(k, 50 + i) < 0.4f ? 4.5f * s : 0);
            p.line(c, px, y - high * 0.9f, px + way * 0.8f, end, 2.1f, 0x231c12, 0.95f);
            p.line(c, px, y - high * 0.9f, px + way * 0.8f, end, 0.8f, 0x857a5c, 1);
        }
        bough(p, c, x, y - knee + 1, mx, my, 2.2f * s);
        bough(p, c, mx, my, ex, ey, 1.6f * s);
        const float r = (4.8f + 1.5f * a) * s;
        leaves(x - way * 1.5f * s, y - high - r * 0.2f, r * 0.95f, r * 0.65f, 0.93f, 1);
        leaves(ex + way * r * 0.2f, ey - r * 0.25f, r * 0.95f, r * 0.6f, 0.97f, 2);
        leaves(mx, my - r * 0.75f, r * 1.25f, r * 0.72f, 1.05f, 3);
    } else { // young
        const float knee = (4.5f + 1.5f * a) * s, ry = (6.0f + 2.5f * b) * s;
        foot(knee, 4.2f * s, 4);
        bough(p, c, x, y - knee + 1.5f, x, y - knee - 2.5f * s, 1.5f);
        leaves(x, y - knee - ry * 0.95f, (4.0f + a) * s, ry, 1.0f, 1, 0.8f);
    }
    if (wet) // ripples around the outer roots
        for (const float side : {-1.0f, 1.0f}) {
            const float rx = x + side * spread * 0.95f;
            p.line(c, rx - 2.8f, y + 2.7f, rx + 2.8f, y + 2.7f, 0.9f, 0xb9c9ac, 0.55f);
        }
}

void mangroveMark(const Piece& p, Canvas& c, const Mark& k) {
    const float kind = roll(k, 1), x = k.x, y = k.y;
    const float in = mangroveWater(p.m_.seed, x, y, p.amountAt(k.ground, x, y));
    if (kind < 0.84f) {
        mangroveTree(p, c, k, in > 1.5f);
    } else if (kind < 0.88f) { // a dead one
        if (k.size > 0.8f) p.gnarled(c, x, y, (15 + 6 * roll(k, 2)) * k.size, 2.2f, true, k.h);
    } else if (in > 1.5f) { // young shoots standing in the water
        for (int i = 0; i < 4; ++i) {
            const float px = x + (static_cast<float>(i) - 1.5f) * 2.6f, py = y + 2 * (roll(k, 30 + i) - 0.5f);
            const float high = (4 + 3.5f * roll(k, 34 + i)) * k.size;
            if (p.m_.above) {
                p.foliage(c, px, py + 6 * (roll(k, 38 + i) - 0.5f), 2, 2, 0x5c7a42, k.h + static_cast<std::uint32_t>(i),
                          0.3f);
                continue;
            }
            p.line(c, px, py, px + 0.5f, py - high, 1.2f, 0x2a2f1a, 0.9f);
            p.foliage(c, px + 0.5f, py - high, 1.7f, 1.9f, 0x5c7a42, k.h + static_cast<std::uint32_t>(i), 0.2f);
        }
    } else if (k.size > 0.88f) { // roots breathing through the mud
        for (int i = 0; i < 8; ++i) {
            const float px = x + 15 * (roll(k, 30 + i) - 0.5f), py = y + 6 * (roll(k, 40 + i) - 0.5f);
            const float high = (2.2f + 2.2f * roll(k, 50 + i)) * k.size;
            if (p.m_.above) {
                p.oval(c, px + 0.4f, py * 1.0f + 0.4f, 1.5f, 1.5f, 0x231c12, 0.8f);
                p.oval(c, px, py, 0.9f, 0.9f, 0x8a7e60, 1);
                continue;
            }
            p.line(c, px, py, px + 0.4f, py - high, 2.2f, 0x231c12, 0.85f);
            p.line(c, px - 0.2f, py, px + 0.3f, py - high, 0.9f, 0x8a7e60, 1);
        }
    }
}

void mangroveInk(const Piece& p, Canvas& c, const Mark& k) {
    const Pen pen{p, c, k.x, k.y};
    const float u = roll(k, 1), v = roll(k, 2), r = (6.6f + 3.4f * u) * k.size, knee = 6.0f * k.size,
                under = knee + 3.5f * k.size;
    pen.paper(0, -under - r * 0.6f, r * 1.2f, r * 0.62f, 0xc3c596);
    // A scalloped crown.
    pen.arc(-r * 0.7f, -under - r * 0.42f, r * 0.55f, r * 0.5f, kHalfTurn * 0.6f, kHalfTurn * 1.75f);
    pen.arc(r * 0.7f, -under - r * 0.42f, r * 0.55f, r * 0.5f, kHalfTurn * 1.25f, kHalfTurn * 2.4f);
    pen.arc(0, -under - r * 0.82f, r * 0.62f, r * 0.55f, kHalfTurn * 1.08f, kHalfTurn * 1.92f);
    pen.arc(0, -under - r * 0.18f, r * 0.42f, r * 0.2f, 0, kHalfTurn);
    for (int i = 0; i < 3; ++i) {
        const float f = static_cast<float>(i);
        pen(r * (0.35f + 0.22f * f), -under - r * 0.12f, r * (0.52f + 0.2f * f), -under - r * 0.52f, 0.5f);
    }
    for (const float foot : {-0.95f, -0.42f, 0.4f, 0.95f}) // roots, arching down
        pen.arc(foot * r * 0.5f, 0, r * std::abs(foot) * 0.5f, knee * (0.65f + 0.3f * std::abs(foot)),
                foot < 0 ? kHalfTurn : 2 * kHalfTurn, foot < 0 ? 1.75f * kHalfTurn : 1.25f * kHalfTurn, 0.72f);
    for (const float w : {-0.9f, 0.9f}) pen(w, -under, w, -knee * 0.7f);
    pen(-r * 1.25f, 2.6f, r * (0.2f + 0.5f * v), 2.6f, 0.6f);
    pen(-r * 0.1f, 5.2f, r * 1.3f, 5.2f, 0.45f);
}

// ---- Salt flats

Rgb saltFlatsGround(const Spot& s) {
    const float x = s.x, y = s.y;
    const float dust = noise(s.seed + 332, (x + y * 0.6f) / 58, y / 27);
    Rgb salt = mix(s.base(0xe9e2d2, 0xf5f0e4, 0.018f), rgb(0xd9cdb6), 0.5f * ramp(0.55f, 0.9f, dust));
    salt = mix(rgb(0xd2c7a9), salt, ramp(0.35f, 0.75f, s.amount));
    // The crust has pushed up into ridges in some stretches; they thin out into nothing.
    const float dry = ramp(0.50f, 0.34f, dust) * ramp(0.7f, 0.95f, s.amount);
    if (dry <= 0) return salt;
    const float bend = noise(s.seed + 334, x / 15, y / 11);
    const float wide = 0.065f * dry * ramp(0.42f, 0.68f, bend);
    if (wide < 0.012f) return salt;
    const float edge = cells(s.seed + 335, (x + 13 * bend) / 34, (y + 9 * (1 - bend)) / 19).edge;
    return lit(salt, 1 - 0.17f * std::min(1.0f, wide / 0.06f) * ramp(wide, wide * 0.25f, edge));
}

// Salt raked into a heap: a low cone, white to the light and warm gray behind.
void saltHeap(const Piece& p, Canvas& c, float x, float y, float w, float h, std::uint32_t salt) {
    if (p.m_.above) return p.topHeap(c, x, y, w * 1.1f, 0xefeadd, salt, 0.12f);
    const float top = x + (unitOf(salt >> 5) - 0.6f) * w * 0.35f;
    p.oval(c, x + w * 0.6f, y + 0.2f, w * 1.25f, std::max(1.8f, w * 0.3f), 0x6d6353, 0.40f, true);
    p.shaded(c, x - w - 1, y - h - 1, x + w + 1, y + 3, 0xefeadd, [&](float px, float py) {
        const float up = y - py, e = std::min(1.0f, std::abs(px - top) / (px < top ? top - x + w : x + w - top));
        const float high = h * (1 - std::pow(e, 1.6f)) + (noise(salt, px / 2.6f, 1) - 0.5f) * 0.9f;
        const float inside = std::min((high - up) * 0.75f, up + 1.5f * (1 - e * e));
        const float across = px - top - (h - up) * 0.16f + (noise(salt + 1, py / 2.4f, 2) - 0.5f) * 2;
        const float light = 1.08f - 0.27f * ramp(-0.8f, 1.6f, across);
        return std::pair{std::clamp(inside + 0.5f, 0.0f, 1.0f), 0.42f + (light - 0.42f) * ramp(0.2f, 1.3f, inside)};
    });
}

// The shallow pools: some of the salt's own spots, each a whole pool or none. It lies behind its spot.
constexpr std::pair<float, float> kSaltSpacing{22.0f, 1.0f};
struct Pool {
    float x, y, rx, ry;
};
bool wantsPool(std::uint32_t h) { return Piece::rollOf(h, 8) < 0.13f; }
Pool poolOf(std::uint32_t h, float x, float y) {
    const float a = Piece::rollOf(h, 2), rx = 13 + 17 * a, ry = rx * 0.42f;
    return {x, y - ry, rx, ry};
}
// Whether all of it lies on the salt, off the beach.
bool poolFits(const Piece& p, const Mark& k, const Pool& q) {
    const auto open = [&](float x, float y) { return p.coastAt(x, y) > 17 && p.amountAt(k.ground, x, y) > 0.62f; };
    return open(q.x - q.rx, q.y) && open(q.x + q.rx, q.y) && open(q.x, q.y - q.ry) && open(q.x, q.y + q.ry);
}
// Whether another spot may have a pool here; of two pools too close to each other, one gives way.
bool nearPool(const Piece& p, const Mark& k, bool pool) {
    const float gap = kSaltSpacing.first; // the spots, placed as `drawMarks` does
    const int ci = floorOf(k.x / gap), cj = floorOf(k.y / gap);
    const Pool own = poolOf(k.h, k.x, k.y);
    for (int j = cj - 3; j <= cj + 3; ++j)
        for (int i = ci - 5; i <= ci + 4; ++i) {
            const std::uint32_t h = hashOf(p.m_.seed + 200 + static_cast<std::uint32_t>(k.ground), i, j);
            if (h == k.h || !wantsPool(h)) continue;
            if (pool && h < k.h) continue;
            const Pool q = poolOf(h, (static_cast<float>(i) + unitOf(h) + (j & 1 ? 0.5f : 0.0f)) * gap,
                                  (static_cast<float>(j) + unitOf(h >> 16)) * gap);
            const float dx =
                pool ? std::abs(q.x - own.x) / (q.rx + own.rx + 5) : std::abs(q.x - k.x) / (q.rx * 1.2f + 8);
            const float dy =
                pool ? std::abs(q.y - own.y) / (q.ry + own.ry + 5) : std::abs(q.y - k.y + 2) / (q.ry * 1.2f + 6);
            if (dx * dx + dy * dy < 1 && poolFits(p, k, q)) return true;
        }
    return false;
}

// Still water that mirrors the sky, with a rim of clean white salt.
void saltPool(const Piece& p, Canvas& c, const Pool& q, std::uint32_t h) {
    // A wide body with smaller bays grown onto it, a tongue of salt reaching in, and often a puddle beside it.
    const auto at = [h](int n) { return Piece::rollOf(h, 40 + n); };
    const float way = at(0) < 0.5f ? -1.0f : 1.0f, up = at(1) < 0.5f ? -1.0f : 1.0f;
    constexpr float kFlat = 0.46f; // as high as wide, seen from the side
    struct Lobe {
        float x, y, r;
    };
    const float R = q.rx;
    const std::array<Lobe, 4> bays = {Lobe{-way * 0.28f * R, 0, (0.40f + 0.12f * at(2)) * R},
                                      {way * 0.34f * R, up * (0.05f + 0.35f * at(3)) * R, (0.22f + 0.18f * at(4)) * R},
                                      {way * (0.5f * at(5) - 0.3f) * R, -up * (0.3f + 0.2f * at(6)) * R, 0.26f * R},
                                      {way * 0.62f * R, up * (0.5f * at(7) - 0.1f) * R, (0.10f + 0.16f * at(8)) * R}};
    const Lobe tongue{way * (0.02f + 0.2f * at(9)) * R, up * 0.62f * R, (0.20f + 0.18f * at(10)) * R};
    const Lobe puddle{-way * 0.95f * R, up * 0.45f * R, at(11) < 0.6f ? (0.08f + 0.09f * at(12)) * R : -9.0f};
    const auto in = [&](float px, float py) { // pixels from the edge, over 0 in the water
        const float x = px - q.x, y = (py - q.y) / kFlat;
        const auto inside = [&](const Lobe& l) {
            const float dx = x - l.x, dy = y - l.y, d = std::sqrt(dx * dx + dy * dy) + 0.001f;
            // Back to pixels of the picture, where it's flatter.
            return (l.r - d) * std::sqrt(dx * dx + dy * dy * kFlat * kFlat) / d;
        };
        const auto join = [](float a, float b) { // rounded where they meet
            const float near = std::max(0.0f, 1 - std::abs(a - b) / 5);
            return std::max(a, b) + near * near * 1.25f;
        };
        float most = inside(bays[0]);
        for (std::size_t i = 1; i < bays.size(); ++i) most = join(most, inside(bays[i]));
        most = -join(-most, inside(tongue));
        return std::max(most, inside(puddle)) + (noise(h, px / 7, py / 4.5f) - 0.5f) * 2.2f;
    };
    const auto layer = [&](std::uint32_t color, const std::function<float(float, float)>& cover) {
        p.shape(c, q.x - q.rx * 1.2f - 5, q.y - q.ry * 1.2f - 5, q.x + q.rx * 1.2f + 5, q.y + q.ry * 1.2f + 5, color,
                cover);
    };
    layer(0xfdfbf4, [&](float px, float py) { // wider in some places than in others
        const float wide = 2.2f + 4.5f * noise(h + 3, px / 11, py / 8);
        return 0.95f * ramp(-wide, -0.3f * wide, in(px, py));
    });
    layer(0x8aa5ab, [&](float px, float py) { return std::clamp(in(px, py) + 0.5f, 0.0f, 1.0f); });
    layer(0xcbdad8, [&](float px, float py) { return ramp(0.6f, 1.4f, in(px, py - 0.8f)); });
    layer(0xaec5c9, [&](float px, float py) { return ramp(2.6f, 3.4f, in(px, py - 0.4f)); });
    layer(0xe6edea, [&](float px, float py) { // bright bands of sky
        return 0.85f * ramp(1.6f, 2.4f, in(px, py)) * ramp(0.60f, 0.68f, noise(h + 2, px / 24, py / 3.4f));
    });
}

// Slabs of crust that have pushed each other up.
void saltSlabs(const Piece& p, Canvas& c, const Mark& k) {
    if (p.m_.above) {
        const int slabs = 3 + static_cast<int>(roll(k, 20) * 1.9f);
        for (int i = 0; i < slabs; ++i) { // broken crust, some of it over the rest
            const float turn =
                kHalfTurn * 2 * (static_cast<float>(i) + 0.5f * roll(k, 30 + i)) / static_cast<float>(slabs);
            const float out = (i + 1 < slabs ? 5.5f : 0.0f) * k.size;
            p.topStone(c, k.x + std::cos(turn) * out, k.y + std::sin(turn) * out,
                       (3.6f + 3.4f * roll(k, 34 + i)) * k.size, i % 2 ? 0xcfc7b4 : 0xdcd5c4,
                       k.h + static_cast<std::uint32_t>(i), {0.86f, 0, false, 0, 0x6d6353});
        }
        return;
    }
    const int count = 2 + static_cast<int>(roll(k, 20) * 2.9f);
    const float s = k.size, way = roll(k, 21) < 0.5f ? -1.0f : 1.0f;
    p.oval(c, k.x + 3, k.y + 0.6f, 5.5f * static_cast<float>(count) * s, 2.6f, 0x6d6353, 0.4f, true);
    for (int i = 0; i < count; ++i) {
        const float x = k.x + (static_cast<float>(i) - 0.5f * static_cast<float>(count - 1)) * 4.6f * s;
        const float y = k.y + 2.4f * (roll(k, 30 + i) - 0.5f), w = (3.6f + 1.8f * roll(k, 34 + i)) * s;
        const float high = (3.6f + 5.0f * roll(k, 38 + i)) * s, lean = way * (1 + 3.5f * roll(k, 42 + i)) * s;
        const float slope = 0.12f + 0.4f * roll(k, 46 + i); // broken off at a slant
        const std::array<std::pair<float, float>, 4> front = {
            std::pair{x - w, y}, {x - w + lean, y - high}, {x + w * 0.7f + lean, y - high * slope}, {x + w, y + 0.8f}};
        const std::array<std::pair<float, float>, 4> side = {
            front[3], front[2], {front[2].first + 2.2f * s, front[2].second + 1.4f}, {x + w + 1.8f * s, y + 0.2f}};
        p.face(c, side, 0xefeadd, 0.76f, k.h + 1);
        p.face(c, front, 0xefeadd, 1.02f, k.h + static_cast<std::uint32_t>(i));
        for (const auto& [from, to] : {std::pair{front[0], front[1]},
                                       {front[1], front[2]},
                                       {front[2], side[2]},
                                       {side[2], side[3]},
                                       {front[2], front[3]}})
            p.line(c, from.first, from.second, to.first, to.second, 0.9f, 0x7d7462, 0.8f);
    }
}

void saltFlatsMark(const Piece& p, Canvas& c, const Mark& k) {
    const float kind = roll(k, 1), a = roll(k, 2), b = roll(k, 3), x = k.x, y = k.y, s = k.size;
    if (const Pool q = poolOf(k.h, x, y); wantsPool(k.h) && poolFits(p, k, q)) {
        if (!nearPool(p, k, true)) saltPool(p, c, q, k.h);
        return;
    }
    if (s < 0.72f || nearPool(p, k, false)) return; // white heaps on grass would look like snow
    // Half the spots stay bare, but not in a small patch, or it might show nothing.
    const bool alone = p.aloneIn(k);
    if (roll(k, 7) < 0.5f && !alone) return;
    if (kind < 0.24f && s > 0.85f && !alone) {
        saltSlabs(p, c, k);
    } else if (kind < 0.44f || alone) {
        const float w = (3.6f + 2.8f * a) * s, h = w * (0.66f + 0.22f * b);
        if (b > 0.35f) saltHeap(p, c, x + w * 1.5f, y - 1.6f, w * 0.72f, h * 0.68f, k.h + 1);
        saltHeap(p, c, x, y, w, h, k.h);
        if (a > 0.6f) saltHeap(p, c, x - w * 1.15f, y + 1.8f, w * 0.5f, h * 0.46f, k.h + 2);
    } else if (kind < 0.54f) {
        p.dryShrub(c, x, y, (3.6f + 2 * a) * s, 0x7d6a4c, k.h);
    } else if (kind < 0.62f) { // a stone half sunk in the salt
        const float w = (3.4f + 2.2f * a) * s;
        p.dryStone(c, x, y, w, w * 0.62f, 0xa39884, k.h);
        p.oval(c, x - w * 0.1f, y + 1.1f, w * 1.15f, 1.1f, 0xf4efe3, 0.9f, true);
    }
}

// Crust in some stretches, as in the painted look.
float saltFlatsTexture(std::uint32_t seed, float x, float y) {
    const float bend = noise(seed + 334, x / 15, y / 11);
    const float there = ramp(0.58f, 0.74f, noise(seed + 336, x / 52, y / 40)) * ramp(0.42f, 0.62f, bend);
    if (there < 0.1f) return 0;
    const float edge = cells(seed + 335, (x + 13 * bend) / 38, (y + 9 * (1 - bend)) / 22).edge;
    return 0.6f * there * (1 - ramp(0.02f, 0.02f + 0.025f * there, edge));
}

void saltFlatsInk(const Piece& p, Canvas& c, const Mark& spot) {
    Mark k = spot; // moved a little, or they stand in rows
    k.x += 14 * (roll(k, 11) - 0.5f);
    k.y += 18 * (roll(k, 12) - 0.5f);
    if (p.coastAt(k.x, k.y) < 14) return;
    const Pen pen{p, c, k.x, k.y};
    const bool alone = p.aloneIn(k);
    if (roll(k, 7) < 0.52f && !alone) return;
    const float u = alone ? 0.0f : roll(k, 1), v = roll(k, 2), s = k.size;
    if (u < 0.55f && p.m_.above) { // heaps, their dark sides hatched
        const int count = 1 + static_cast<int>(v * v * 2.99f);
        for (int i = 0; i < count; ++i) {
            const float r = (3.4f + 1.8f * roll(k, 20 + i)) * s, turn = kHalfTurn * 2 * roll(k, 24);
            const float x = std::cos(turn + 2 * static_cast<float>(i)) * 8 * (i > 0),
                        y = std::sin(turn + 2 * static_cast<float>(i)) * 8 * (i > 0);
            pen.paper(x, y, r, r, 0xf3ead3);
            pen.arc(x, y, r, r, 0, 2 * kHalfTurn, 0.85f);
            for (int n = 0; n < 5; ++n) {
                const float way = -0.4f + 0.55f * static_cast<float>(n), cs = std::cos(way), sn = std::sin(way);
                pen(x + cs * r * 0.35f, y + sn * r * 0.35f, x + cs * r * 0.85f, y + sn * r * 0.85f, 0.6f);
            }
        }
    } else if (u < 0.55f) { // steep heaps, alone or two or three in a row

        const int count = 1 + static_cast<int>(v * v * 2.99f);
        for (int i = 0; i < count; ++i) {
            const float r = (3.6f + 1.8f * roll(k, 20 + i)) * s, high = r * (1.55f + 0.3f * roll(k, 24 + i));
            const float x = (static_cast<float>(i) - 0.5f * static_cast<float>(count - 1)) * 11 * s;
            const float y = 3 * (roll(k, 28 + i) - 0.5f), top = x + (roll(k, 32 + i) - 0.5f) * r * 0.4f;
            p.triangle(c, k.x + x - r, k.x + x + r, k.x + top, k.y + y - high, k.y + y, 0xf3ead3, 1);
            pen(x - r - 1.6f, y, x + r + 2.2f, y, 0.75f);
            pen(x - r, y, top, y - high);
            pen(top, y - high, x + r, y);
            const int strokes = 2 + static_cast<int>(roll(k, 36 + i) * 1.99f);
            for (int n = 0; n < strokes; ++n) { // hatched on the right
                const float t = 0.30f + 0.24f * static_cast<float>(n), sx = top + (x + r - top) * t;
                pen(sx - 0.7f, y - high * (1 - t) + 1.8f, sx - 0.2f - 0.12f * r, y - 0.8f, 0.55f);
            }
        }
    } else if (u < 0.85f) { // a pool: an uneven shore around lines of still water
        if (s < 0.85f) return;
        const float r = (10 + 5 * v) * s;
        const auto shore = [&](float turn) { // how far it is that way, about 1
            const float cs = std::cos(turn), sn = std::sin(turn);
            return 0.55f + 0.85f * noise(k.h, 9 + 1.5f * cs, 9 + 1.5f * sn) + 0.12f * std::sin(3 * turn + 6.28318f * v);
        };
        const auto reach = [&](float turn) {
            return std::pair{r * shore(turn) * std::cos(turn), r * 0.42f * shore(turn) * std::sin(turn)};
        };
        p.shape(c, k.x - r * 1.6f, k.y - r * 0.8f, k.x + r * 1.6f, k.y + r * 0.8f, 0xd9dcc9, [&](float px, float py) {
            const float dx = (px - k.x) / r, dy = (py - k.y) / (r * 0.42f);
            return dx * dx + dy * dy < std::pow(shore(std::atan2(dy, dx)), 2.0f) ? 1.0f : 0.0f;
        });
        constexpr int kParts = 22;
        for (int i = 0; i < kParts; ++i) {
            const auto [x0, y0] = reach(2 * kHalfTurn * static_cast<float>(i) / kParts);
            const auto [x1, y1] = reach(2 * kHalfTurn * static_cast<float>(i + 1) / kParts);
            pen(x0, y0, x1, y1, 0.85f);
        }
        pen(-r * 0.42f, -0.9f, r * 0.12f, -0.9f, 0.5f);
        pen(-r * 0.05f, 1.3f, r * 0.40f, 1.3f, 0.5f);
    } else if (p.m_.above) {
        p.inkTuft(c, k.x, k.y, 3.6f, k.h, 0.75f);
    } else {
        pen(0, 0, 0.5f, -6);
        pen(0.2f, -2.5f, 3, -5.5f, 0.75f);
        pen(-0.1f, -1.5f, -3, -4.5f, 0.75f);
    }
}

} // namespace

const Art kFlowerMeadow = [] {
    Art a;
    a.ground = flowerMeadowGround;
    a.mark = flowerMeadowMark;
    a.spacing = {7.5f, 1.0f};
    a.tint = 0xd6cb9d;
    a.ink = flowerMeadowInk;
    a.inkSpacing = {28, 0.75f};
    return a;
}();
const Art kBeach = [] {
    Art a;
    a.ground = beachGround;
    a.mark = beachMark;
    a.spacing = {24, 0.85f};
    a.tint = 0xf0dfae;
    a.ink = beachInk;
    a.inkSpacing = {17, 0.85f};
    a.room = 7;
    return a;
}();
const Art kMangrove = [] {
    Art a;
    a.ground = mangroveGround;
    a.border = mangroveBorder;
    a.mark = mangroveMark;
    a.spacing = {19, 0.95f};
    a.tint = 0x98ab88;
    a.ink = mangroveInk;
    a.inkSpacing = {27, 0.95f};
    a.room = 7;
    a.glades = true;
    a.beach = false;
    return a;
}();
const Art kSaltFlats = [] {
    Art a;
    a.ground = saltFlatsGround;
    a.mark = saltFlatsMark;
    a.spacing = kSaltSpacing;
    a.tint = 0xf1e9d6;
    a.texture = saltFlatsTexture;
    a.ink = saltFlatsInk;
    a.inkSpacing = {30, 1.0f};
    return a;
}();

} // namespace dnd::paint
