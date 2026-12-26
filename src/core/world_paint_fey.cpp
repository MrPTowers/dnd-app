// Terrains of the fey and the shadows, in both looks.
#include "core/world_paint_art.h"

namespace dnd::paint {

namespace {

using Mark = Piece::Mark;
using Point = std::pair<float, float>;

constexpr float kTurn = 6.28318f;

float partOf(float v) { return v - std::floor(v); }

// The thin dark edge around every shape: `inside` is how far a pixel is from it.
float edged(float light, float inside) {
    return Piece::kEdgeLight + (light - Piece::kEdgeLight) * ramp(0.4f, 1.5f, inside);
}

// A stem from (x, y) up to (x + lean, y - h), bowed to one side on its way and lit on its left. `rings`: how many
// bands run around it.
void bowedStem(const Piece& p, Canvas& c, float x, float y, float h, float lean, float bow, float foot, float top,
               std::uint32_t color, float rings = 0) {
    const float reach = std::abs(lean) + std::abs(bow) + foot * 1.6f + 2;
    p.shaded(c, x - reach, y - h - 1, x + reach, y + 2, color, [&](float px, float py) {
        const float up = std::clamp((y - py) / h, 0.0f, 1.0f);
        const float half = (top + (foot - top) * (1 - up) * (1 - up)) / 2 + 0.7f + foot * 0.3f * ramp(0.16f, 0, up);
        const float dx = px - x - lean * up - bow * 4 * up * (1 - up);
        const float inside = std::min({half - std::abs(dx), y + 1 - 0.5f * dx * dx / half - py, py - y + h + 0.5f});
        const float cover = std::clamp(inside + 0.5f, 0.0f, 1.0f);
        if (cover <= 0) return std::pair{0.0f, 0.0f};
        float light = 1.10f - 0.36f * ramp(-0.5f, 0.9f, dx / half);
        if (rings > 0) light -= 0.24f * ramp(0.25f, 0.02f, partOf(up * rings + 0.12f * dx * dx / half));
        return std::pair{cover, edged(light, inside)};
    });
}

// A pen drawing around a spot: strokes given from the spot, all of one width.
struct Pen {
    const Piece& p;
    Canvas& c;
    float x, y;
    void operator()(float x0, float y0, float x1, float y1, float a = 0.9f) const {
        p.line(c, x + x0, y + y0, x + x1, y + y1, 1.25f, kInk, a);
    }
    // A bent stroke: `bow` is how far its middle is off the straight one, to its right.
    void bent(Point from, Point to, float bow, float a = 0.9f) const {
        const float dx = to.first - from.first, dy = to.second - from.second;
        const float len = std::max(0.01f, std::sqrt(dx * dx + dy * dy));
        Point last = from;
        constexpr int kParts = 5;
        for (int i = 1; i <= kParts; ++i) {
            const float t = static_cast<float>(i) / kParts, off = bow * 4 * t * (1 - t) / len;
            const Point next{from.first + dx * t - dy * off, from.second + dy * t + dx * off};
            (*this)(last.first, last.second, next.first, next.second, a);
            last = next;
        }
    }
    // Paper under a drawing, so what's behind doesn't show through.
    void paper(float cx, float cy, float rx, float ry, std::uint32_t color) const {
        p.oval(c, x + cx, y + cy, rx, ry, color, 1);
    }
};

// ---- Enchanted forest

Rgb enchantedForestGround(const Spot& s) {
    const float moss = ramp(0.45f, 0.75f, fbm(s.seed + 300, s.x / 26, s.y / 19));
    return mix(s.base(0x4d7058, 0x628468, 0.13f), rgb(0x769068), moss * 0.55f);
}

// A crown wound up like a snail's shell: its outline runs on inward as a crease.
void woundCrown(const Piece& p, Canvas& c, float x, float y, float rx, float ry, std::uint32_t leaf, std::uint32_t h,
                float way) {
    constexpr float kGap = 0.40f; // from one winding to the next
    const float from = 0.12f + 0.25f * Piece::rollOf(h, 3);
    p.shaded(c, x - rx * 1.2f, y - ry * 1.2f, x + rx * 1.2f, y + ry * 1.2f, leaf, [&](float px, float py) {
        const float dx = (px - x) / rx, dy = (py - y) / ry, d = std::sqrt(dx * dx + dy * dy);
        const float along = partOf(std::atan2(dy, dx * way) / kTurn + from);
        const float uneven = 0.20f * (noise(h, 9 + 3.5f * dx / (d + 0.01f), 9 + 3.5f * dy / (d + 0.01f)) - 0.5f);
        const float in = (1.08f + uneven - d) / kGap - along; // windings in from the outline
        const float inside = in * kGap * std::min(rx, ry), cover = std::clamp(inside + 0.5f, 0.0f, 1.0f);
        if (cover <= 0) return std::pair{0.0f, 0.0f};
        const float turn = partOf(in), side = dx * 0.72f + dy * 0.62f;
        const float crease = d > 0.2f && in > 0.8f ? ramp(0.42f, 0.0f, turn) : 0.0f;
        const float light = 1.10f - 0.36f * side - 0.50f * crease + 0.10f * ramp(0.45f, 0.75f, turn) +
                            0.16f * (noise(h + 2, px / 1.9f, py / 1.9f) - 0.5f);
        return std::pair{cover, edged(light, inside)};
    });
}

// A round top with long leaves hanging down all around, nearly to the ground.
void weepingCrown(const Piece& p, Canvas& c, float x, float top, float rx, float high, std::uint32_t leaf,
                  std::uint32_t h) {
    p.shaded(c, x - rx - 2, top - 1, x + rx + 2, top + high + 2, leaf, [&](float px, float py) {
        const float down = std::clamp((py - top) / high, 0.0f, 1.0f);
        const float u = (px - x) / rx, wide = std::abs(u);
        if (wide >= 1) return std::pair{0.0f, 0.0f};
        const float roof = top + high * 0.50f * (1 - std::sqrt(1 - wide * wide));
        const float strand = noise(h, u * rx / 1.5f, 1.0f + down * 0.8f), lock = noise(h + 4, u * 2.6f + 7, 3);
        // Longer to the sides, open a little around the stem.
        const float ends =
            top + high * (0.66f + 0.18f * ramp(0.1f, 0.7f, wide) + 0.40f * (strand - 0.45f) + 0.55f * (lock - 0.5f));
        const float inside = std::min({py - roof, ends - py, (1 - wide) * rx});
        const float cover = std::clamp(inside + 0.5f, 0.0f, 1.0f);
        if (cover <= 0) return std::pair{0.0f, 0.0f};
        const float light = 1.18f - 0.34f * ramp(-0.5f, 0.9f, u) - 0.26f * ramp(0.2f, 0.9f, down) +
                            0.95f * (strand - 0.5f) * ramp(0.08f, 0.35f, down);
        return std::pair{cover, edged(light, inside)};
    });
}

// Small mushrooms with a soft light around them, and specks of light above.
void glowingMushrooms(const Piece& p, Canvas& c, const Mark& k) {
    if (p.m_.above) {
        p.oval(c, k.x, k.y, 10 * k.size, 10 * k.size, 0xbfe0bc, 0.5f, true);
        for (int i = 0; i < 4; ++i)
            p.topCap(c, k.x + 11 * (Piece::rollOf(k.h, 21 + i) - 0.5f), k.y + 11 * (Piece::rollOf(k.h, 31 + i) - 0.5f),
                     (1.9f + 1.0f * Piece::rollOf(k.h, 41 + i)) * k.size, 0xc6e2c8, k.h + static_cast<std::uint32_t>(i),
                     0.6f, false);
        return;
    }
    const float s = k.size;
    p.oval(c, k.x, k.y - 1, 9.5f * s, 5.5f * s, 0xbfe0bc, 0.50f, true);
    const int count = 2 + static_cast<int>(Piece::rollOf(k.h, 20) * 2.5f);
    for (int i = 0; i < count; ++i) {
        const float x = k.x + (static_cast<float>(i) - 0.5f * static_cast<float>(count - 1)) * 4.4f * s;
        const float y = k.y + (Piece::rollOf(k.h, 21 + i) - 0.5f) * 3.5f;
        const float w = (1.9f + 1.0f * Piece::rollOf(k.h, 31 + i)) * s,
                    h = (2.6f + 2.6f * Piece::rollOf(k.h, 41 + i)) * s;
        p.line(c, x, y, x, y - h, 2.4f, 0x2c3f3a, 0.9f);
        p.line(c, x, y, x, y - h, 1.1f, 0xe6ecd8, 1);
        p.shaded(c, x - w - 2, y - h - w - 2, x + w + 2, y - h + 2, 0xc6e2c8, [&](float px, float py) {
            const float dx = (px - x) / (w + 0.6f), dy = (y - h + 0.6f - py) / (w * 0.95f + 0.6f);
            const float inside = std::min((1 - std::sqrt(dx * dx + dy * dy)) * w, y - h + 0.8f - py);
            return std::pair{std::clamp(inside + 0.5f, 0.0f, 1.0f),
                             0.4f + (0.72f - 0.12f * dx) * ramp(-0.1f, 0.7f, inside)};
        });
    }
    for (int i = 0; i < 2; ++i) {
        const float x = k.x + (Piece::rollOf(k.h, 51 + i) - 0.5f) * 24 * s,
                    y = k.y - (4 + 13 * Piece::rollOf(k.h, 61 + i)) * s;
        p.oval(c, x, y, 2.8f, 2.8f, 0xd2ecc8, 0.5f, true);
        p.oval(c, x, y, 0.6f, 0.6f, 0xf0f2cf, 0.9f);
    }
}

void enchantedForestMark(const Piece& p, Canvas& c, const Mark& k) {
    const float kind = Piece::rollOf(k.h, 1), a = Piece::rollOf(k.h, 2), b = Piece::rollOf(k.h, 3), s = k.size;
    if (kind < 0.07f && s > 0.85f) return glowingMushrooms(p, c, k);
    // Violet stands in groves of its own, with hardly a stray tree; all the rest is teal.
    const float grove = noise(p.m_.seed + 303, k.x / 80, k.y / 80) + (Piece::rollOf(k.h, 11) - 0.5f) * 0.10f;
    const std::uint32_t leaf =
        grove > 0.68f ? p.leafOf(k, 0x6b6178, 0x7a6f86, 0x857a88) : p.leafOf(k, 0x4c7168, 0x5f8274, 0x748c78);
    const float way = b < 0.5f ? -1.0f : 1.0f, x = k.x, y = k.y;
    constexpr std::uint32_t kBark = 0xc3bba6;
    if (p.m_.above) {
        if (kind < 0.40f) { // the same crowns, each seen from over its top
            const float r = (8.2f + 3.2f * a) * s;
            p.crownShadow(c, x, y, r);
            woundCrown(p, c, x, y, r, r, leaf, k.h, way);
        } else if (kind < 0.50f && s > 0.9f) {
            const float r = 8.4f + 1.6f * a, turn = kTurn * b;
            p.crownShadow(c, x, y, r * 1.7f);
            for (int i = 0; i < 3; ++i) {
                const float out = i < 2 ? r * 0.95f : 0.0f, at = turn + 2.6f * static_cast<float>(i);
                const float size = r * (i < 2 ? 0.78f : 1.05f);
                woundCrown(p, c, x + std::cos(at) * out, y + std::sin(at) * out, size, size,
                           shade(leaf, i < 2 ? 0.95 : 1.05), k.h + 1 + static_cast<std::uint32_t>(i),
                           i == 1 ? -way : way);
            }
        } else if (kind < 0.80f) {
            const float r = (8.6f + 3.0f * a) * s;
            p.crownShadow(c, x, y, r);
            for (int i = 0; i < 3; ++i) { // layers, the upper ones smaller
                const float t = static_cast<float>(i) / 2, size = r * (1 - 0.32f * static_cast<float>(i));
                p.foliage(c, x + (i & 1 ? -way : way) * r * 0.16f * (1 - t), y - r * 0.1f * t, size, size,
                          shade(leaf, 0.92 + 0.14 * t), k.h + static_cast<std::uint32_t>(i), 0.14f);
            }
        } else if (kind < 0.92f) { // weeping: long leaves hanging down all around
            const float r = (9.4f + 2.6f * a) * s;
            p.crownShadow(c, x, y, r);
            p.shaded(c, x - r * 1.2f, y - r * 1.2f, x + r * 1.2f, y + r * 1.2f, leaf, [&](float px, float py) {
                const float dx = (px - x) / r, dy = (py - y) / r, d = std::sqrt(dx * dx + dy * dy) + 0.001f;
                const float strand = noise(k.h, 20 + dx / d * 7, 20 + dy / d * 7), edge = 0.78f + 0.42f * strand;
                const float inside = (edge - d) * r, cover = std::clamp(inside + 0.5f, 0.0f, 1.0f);
                const float light = 1.12f - 0.30f * (dx * 0.62f + dy * 0.7f) - 0.12f * d +
                                    0.9f * (strand - 0.5f) * ramp(0.15f, 0.5f, d);
                return std::pair{cover, edged(light, inside)};
            });
        } else {
            p.crownShadow(c, x, y, 5.2f * s);
            p.foliage(c, x, y, (4.8f + a) * s, (4.8f + a) * s, shade(leaf, 0.98), k.h, 0.16f);
        }
        return;
    }
    if (kind < 0.40f) { // a wound crown on a bowed stem
        const float rx = (8.2f + 3.2f * a) * s, ry = rx * (0.84f + 0.12f * b), h = (7.5f + 5 * b) * s;
        p.footShadow(c, x, y, rx);
        bowedStem(p, c, x, y, h + ry * 0.5f, way * 2.6f * s, -way * 1.8f * s, 3.0f * s, 1.8f * s, kBark);
        woundCrown(p, c, x + way * 2.4f * s, y - h - ry * 0.55f, rx, ry, leaf, k.h, way);
    } else if (kind < 0.50f && s > 0.9f) { // an old one: three crowns on a forked stem
        const float rx = 9.0f + 1.6f * a, h = 13 + 4 * b;
        p.footShadow(c, x, y, rx * 1.5f);
        bowedStem(p, c, x, y, h + 3, -way * rx * 0.9f, way * 2.5f, 3.6f, 1.8f, kBark);
        bowedStem(p, c, x + way * 0.6f, y, h + 7, way * rx * 0.7f, -way * 2.5f, 4.6f, 2.2f, kBark);
        woundCrown(p, c, x + way * rx * 1.05f, y - h - rx * 0.15f, rx * 0.72f, rx * 0.62f, shade(leaf, 0.94), k.h + 1,
                   way);
        woundCrown(p, c, x - way * rx * 0.95f, y - h - rx * 0.30f, rx * 0.84f, rx * 0.72f, shade(leaf, 0.98), k.h + 2,
                   -way);
        woundCrown(p, c, x + way * rx * 0.15f, y - h - rx * 0.95f, rx * 1.08f, rx * 0.92f, shade(leaf, 1.05), k.h + 3,
                   way);
    } else if (kind < 0.80f) { // flat layers up a winding stem, open between
        const float w = (8.6f + 3.0f * a) * s, h = (23 + 9 * b) * s;
        p.footShadow(c, x, y, w);
        bowedStem(p, c, x, y, h * 0.90f, way * 1.6f * s, way * 2.8f * s, 3.0f * s, 1.3f * s, kBark);
        constexpr int kLayers = 3;
        for (int i = 0; i < kLayers; ++i) {
            const float t = static_cast<float>(i) / (kLayers - 1), up = 0.42f + 0.54f * t;
            const float off =
                (i & 1 ? -way : way) * w * 0.42f * (1 - t) + way * (1.6f * up + 11.2f * up * (1 - up)) * s;
            const float rx = w * (1.0f - 0.40f * t);
            p.foliage(c, x + off, y - h * up, rx, rx * 0.42f, shade(leaf, 1.05 + 0.12 * t),
                      k.h + static_cast<std::uint32_t>(i), 0.14f, -0.5f);
        }
    } else if (kind < 0.92f) { // weeping
        const float rx = (9.4f + 2.6f * a) * s, h = (22 + 5 * b) * s;
        p.footShadow(c, x, y, rx);
        bowedStem(p, c, x, y, h * 0.6f, way * 1.2f * s, -way * 1.4f * s, 3.4f * s, 2.0f * s, kBark);
        weepingCrown(p, c, x + way * 0.8f * s, y - h, rx, h * 0.92f, shade(leaf, 1.04), k.h);
    } else { // slender and tall
        const float rx = (4.0f + 1.0f * a) * s, ry = (11.0f + 3.0f * b) * s, h = 6 * s;
        p.footShadow(c, x, y, rx);
        bowedStem(p, c, x, y, h + 4, way * 1.0f * s, 0, 2.2f * s, 1.4f * s, kBark);
        p.foliage(c, x + way * s, y - h - ry * 0.8f, rx, ry, shade(leaf, 0.98), k.h, 0.16f, 0.9f);
    }
}

void enchantedForestInk(const Piece& p, Canvas& c, const Mark& k) {
    const float a = Piece::rollOf(k.h, 2), b = Piece::rollOf(k.h, 3), s = k.size, way = b < 0.5f ? -1.0f : 1.0f;
    const Pen pen{p, c, k.x, k.y + 5};
    if (Piece::rollOf(k.h, 1) < 0.10f) { // two little mushrooms and their sparks
        for (const float x : {-3.0f, 3.0f}) {
            const float h = x < 0 ? 5.0f : 3.5f;
            pen(x, 0, x, -h);
            pen.bent({x - 2.8f, -h}, {x + 2.8f, -h}, -2.8f);
            pen(x - 2.8f, -h, x + 2.8f, -h);
        }
        for (const Point& at : {Point{-7, -8}, Point{0, -11}, Point{7, -7}})
            p.oval(c, pen.x + at.first, pen.y + at.second, 0.9f, 0.9f, kInk, 0.7f);
        return;
    }
    if (Piece::rollOf(k.h, 1) > 0.52f) { // flat layers on a winding stem
        const float w = (6.4f + 1.8f * a) * s, h = (14 + 5 * b) * s;
        pen.bent({-1.2f, 0}, {way * 1.5f - 0.5f, -h * 0.8f}, way * 2.2f);
        pen.bent({1.2f, 0}, {way * 1.5f + 0.5f, -h * 0.8f}, way * 2.2f);
        for (int i = 0; i < 3; ++i) {
            const float t = static_cast<float>(i) / 2, rx = w * (1 - 0.42f * t), ry = rx * 0.55f;
            const float cx = (i & 1 ? -way : way) * w * 0.28f * (1 - t) + way * 1.4f, cy = -h * (0.44f + 0.48f * t);
            pen.paper(cx, cy - ry * 0.35f, rx * 0.95f, ry * 0.75f, 0xc6cfae);
            pen.bent({cx - rx, cy}, {cx + rx, cy}, -ry);
            pen.bent({cx - rx, cy}, {cx - rx * 0.1f, cy + 0.4f}, rx * 0.14f);
            pen.bent({cx - rx * 0.1f, cy + 0.4f}, {cx + rx, cy}, rx * 0.14f);
            pen(cx + rx * 0.35f, cy - ry * 0.1f, cx + rx * 0.62f, cy - ry * 0.45f, 0.5f);
        }
        return;
    }
    const float r = (6.2f + 2.6f * a) * s, h = (5.5f + 2.5f * b) * s, mx = way * 2, my = -h - r * 0.8f;
    pen.bent({-1.2f, 0}, {mx - 1, my}, way * 1.3f);
    pen.bent({1.2f, 0}, {mx + 1, my}, way * 1.3f);
    pen.paper(mx, my, r * 1.02f, r * 0.9f, 0xc6cfae);
    // An outline of uneven scallops, and one short curl inside it.
    const auto at = [&](float turn, float d) {
        return Point{mx + way * std::cos(turn) * d, my + std::sin(turn) * d * 0.88f};
    };
    constexpr int kScallops = 7;
    const auto notch = [&](int i) { // where two scallops meet
        const float turn = (static_cast<float>(i) + 0.5f * Piece::rollOf(k.h, 70 + i % kScallops)) * kTurn / kScallops;
        return at(turn, r * (0.86f + 0.18f * Piece::rollOf(k.h, 80 + i % kScallops)));
    };
    for (int i = 0; i < kScallops; ++i) pen.bent(notch(i), notch(i + 1), -way * r * 0.24f);
    constexpr int kParts = 9;
    for (int i = 0; i < kParts; ++i) {
        const auto curl = [&](int n) {
            const float t = static_cast<float>(n) / kParts;
            return at(0.3f + 1.2f * a + t * 4.6f, r * (0.60f - 0.42f * t));
        };
        const Point from = curl(i), to = curl(i + 1);
        pen(from.first, from.second, to.first, to.second, 0.6f);
    }
}

// ---- Cursed forest

// Where mist lies, 0..1.
float mistAt(std::uint32_t seed, float x, float y) { return ramp(0.52f, 0.68f, fbm(seed + 310, x / 84, y / 44)); }

Rgb deadForestGround(const Spot& s) {
    const float ash = fbm(s.seed + 313, s.x / 30, s.y / 20);
    const Rgb c = lit(s.base(0x716f69, 0x85837c, 0.12f), 0.93f + 0.14f * ash);
    return mix(c, rgb(0xbcc1c1), 0.68f * mistAt(s.seed, s.x, s.y) * ramp(0.62f, 0.95f, s.amount));
}

struct Limb {
    float x0, y0, x1, y1, width;
};

// The stem and boughs of a dead tree with claws for twigs, and where its boughs bend, for moss to hang from.
struct DeadTree {
    std::vector<Limb> stem, boughs;
    std::vector<Point> bends;
};
// `snapped`: its top broke off, leaving splinters and a bough or two. `swept`: it leans, and nearly all its boughs
// stream one way.
DeadTree deadTreeOf(std::uint32_t h, float x, float y, float high, float thick, int boughs, bool snapped, bool swept) {
    DeadTree out;
    const float way = Piece::rollOf(h, 7) < 0.5f ? -1.0f : 1.0f, twist = high * (0.05f + 0.07f * Piece::rollOf(h, 8));
    const float lean = way * high * (swept ? 0.24f : 0.22f * (Piece::rollOf(h, 9) - 0.3f)),
                wave = 3.6f + 1.6f * Piece::rollOf(h, 10);
    const auto stemAt = [&](float t) {
        return Point{x + lean * t + way * twist * std::sin(t * wave) * std::min(1.0f, t * 2.5f), y - high * t};
    };
    constexpr int kParts = 6;
    const float top = snapped ? 0.92f : 0.60f; // the rest of its height is boughs
    for (int i = 0; i < kParts; ++i) {
        const float t = static_cast<float>(i) / kParts;
        const auto [x0, y0] = stemAt(t * top);
        const auto [x1, y1] = stemAt((t + 1.0f / kParts) * top);
        out.stem.push_back({x0, y0, x1, y1, thick * (1 - (snapped ? 0.35f : 0.52f) * t)});
    }
    for (const float side : {-1.0f, 1.0f}) // roots
        out.stem.push_back({x, y - thick * 0.5f, x + side * thick * 1.0f, y + 0.6f, thick * 0.42f});
    if (snapped) {
        const auto [tx, ty] = stemAt(top);
        out.stem.push_back({tx - thick * 0.2f, ty, tx - thick * 0.3f, ty - thick * 0.9f, thick * 0.26f});
        out.stem.push_back({tx + thick * 0.2f, ty, tx + thick * 0.3f, ty - thick * 0.4f, thick * 0.26f});
    }
    for (int i = 0; i < boughs; ++i) {
        const float t = boughs > 1 ? static_cast<float>(i) / static_cast<float>(boughs - 1) : 0.4f;
        const float side = (swept ? i != 1 : (i & 1) != 0) ? way : -way,
                    from = 0.48f + 0.52f * t + 0.12f * (Piece::rollOf(h, 40 + i) - 0.5f);
        const auto [x0, y0] = stemAt(top * std::min(snapped ? 0.75f : 1.0f, from));
        const float len = high * (snapped ? 0.32f : 0.54f - 0.08f * t) * (0.7f + 0.5f * Piece::rollOf(h, 20 + i));
        // From upright, and how that changes farther out: some claw up, some droop.
        const float turn = (swept ? 1.60f - 1.15f * t : 1.25f - 0.80f * t) * (0.75f + 0.5f * Piece::rollOf(h, 30 + i));
        const float bend = turn * (swept ? 0.7f + 0.9f * t : 0.15f + 0.95f * Piece::rollOf(h, 50 + i));
        const float x1 = x0 + side * std::sin(turn) * len * 0.55f, y1 = y0 - std::cos(turn) * len * 0.50f;
        const float x2 = x1 + side * std::sin(bend) * len * 0.45f, y2 = y1 - std::cos(bend) * len * 0.45f;
        const float w = thick * (0.50f - 0.10f * t);
        out.boughs.push_back({x0, y0, x1, y1, w});
        out.boughs.push_back({x1, y1, x2, y2, w * 0.62f});
        out.boughs.push_back({x2, y2, x2 + side * len * (bend > 0.9f ? 0.10f : -0.18f),
                              y2 + len * (bend > 0.9f ? 0.20f : -0.20f), w * 0.4f}); // its claw
        if (i % 2 == 0) out.boughs.push_back({x1, y1, x1 + side * len * 0.40f, y1 - len * 0.06f, w * 0.42f});
        out.bends.emplace_back(x1, y1);
    }
    return out;
}

void gravestone(const Piece& p, Canvas& c, const Mark& k) {
    if (p.m_.above) { // the top of the stone, and the grave before it
        const float s = k.size, w = (3.8f + 0.7f * Piece::rollOf(k.h, 2)) * s;
        const auto slab = [&](float y0, float y1, float half, std::uint32_t color, float light) {
            p.shaded(c, k.x - half - 2, y0 - 2, k.x + half + 2, y1 + 2, color, [&](float px, float py) {
                const float in = std::min(half - std::abs(px - k.x - 0.12f * (py - k.y)), std::min(py - y0, y1 - py)) +
                                 0.7f * (noise(k.h, px / 2, py / 2) - 0.5f);
                return std::pair{std::clamp(in + 0.5f, 0.0f, 1.0f),
                                 edged(light + 0.25f * (noise(k.h + 1, px / 1.6f, py / 1.6f) - 0.5f), in)};
            });
        };
        p.oval(c, k.x + 1.5f, k.y + 3.5f, w * 1.6f, w * 2.1f, 0x241f1b, 0.4f, true);
        slab(k.y - 2 * s, k.y + 9 * s, w * 0.85f, 0x6a5f52, 1.0f);
        slab(k.y - 5 * s, k.y - 2 * s, w, 0xb0afa6, 1.08f);
        return;
    }
    const float a = Piece::rollOf(k.h, 2), s = k.size, w = (3.5f + 0.7f * a) * s, h = (10 + 2 * a) * s;
    const float lean = (Piece::rollOf(k.h, 4) < 0.5f ? -1.0f : 1.0f) * (0.14f + 0.14f * a);
    p.footShadow(c, k.x, k.y, w * 1.4f);
    p.shaded(c, k.x - 8, k.y - h - 3, k.x + 9, k.y + 2, 0xb0afa6, [&](float px, float py) {
        const float up = k.y - py, dx = px - k.x - lean * up;
        const auto slab = [&](float at) { // a round top on straight sides
            const float over = std::max(0.0f, up - (h - w));
            return std::min(w - std::sqrt(at * at + over * over), up + 0.8f);
        };
        const float front = slab(dx), back = slab(dx - 1.6f * s), inside = std::max(front, back);
        const float cover = std::clamp(inside + 0.5f, 0.0f, 1.0f);
        if (cover <= 0) return std::pair{0.0f, 0.0f};
        float light = front > 0.2f ? 1.10f - 0.10f * dx / w : 0.62f;
        light += (noise(k.h, px / 1.6f, py / 1.6f) - 0.5f) * 0.18f;
        if (front > 1 && std::abs(up - h * 0.62f) < 0.6f) light -= 0.25f; // worn writing
        return std::pair{cover, edged(light, inside)};
    });
}

void deadForestMark(const Piece& p, Canvas& c, const Mark& k) {
    const float a = Piece::rollOf(k.h, 2), b = Piece::rollOf(k.h, 3), s = k.size;
    if (Piece::rollOf(k.h, 1) < 0.08f && s > 0.9f) return gravestone(p, c, k);
    const float kind = Piece::rollOf(k.h, 5);
    const bool tall = kind < 0.30f || p.aloneIn(k), snapped = !tall && kind > 0.82f,
               small = !tall && !snapped && kind > 0.62f;
    const float high = (tall ? 33 + 6 * a : snapped ? 13 + 6 * a : small ? 16 + 3 * a : 23 + 5 * a) * s;
    const float thick = (tall ? 5.2f + b : snapped ? 4.4f + b : small ? 3.0f + 0.5f * b : 4.0f + 0.9f * b) * s;
    const bool swept = !snapped && !small && Piece::rollOf(k.h, 13) < 0.22f;
    const int boughs = snapped ? (a < 0.5f ? 1 : 2) : tall ? 5 : small ? 3 : 4;
    const std::uint32_t wood = packed(mix(rgb(0x4d453d), rgb(0x5e564d), Piece::rollOf(k.h, 6)));
    if (p.m_.above) {
        if (snapped)
            p.topStump(c, k.x, k.y, thick * 0.8f, shade(wood, 1.4), k.h);
        else
            p.bareCrown(c, k.x, k.y, high * 0.5f, shade(wood, 1.25), 0x231d19, k.h);
        const float mist = mistAt(p.m_.seed, k.x, k.y) * ramp(0.75f, 0.98f, p.amountAt(k.ground, k.x, k.y));
        if (mist > 0.05f) p.oval(c, k.x + 14 * (a - 0.5f), k.y + 14 * (b - 0.5f), 17, 13, 0xc4c8c8, 0.45f * mist, true);
        return;
    }
    const DeadTree tree = deadTreeOf(k.h, k.x, k.y, high, thick, boughs, snapped, swept);
    p.footShadow(c, k.x, k.y, thick * 1.8f);
    for (const auto* limbs : {&tree.boughs, &tree.stem})
        for (const auto& l : *limbs) p.line(c, l.x0, l.y0, l.x1, l.y1, l.width + 1.2f, 0x231d19, 0.95f);
    for (const auto* limbs : {&tree.boughs, &tree.stem}) {
        for (const auto& l : *limbs) p.line(c, l.x0, l.y0, l.x1, l.y1, l.width, shade(wood, 0.78), 1);
        for (const auto& l : *limbs) // the light on its left
            if (l.width > 1.1f)
                p.line(c, l.x0 - 0.24f * l.width, l.y0, l.x1 - 0.24f * l.width, l.y1, l.width * 0.42f, shade(wood, 1.7),
                       0.95f);
    }
    if (!small && Piece::rollOf(k.h, 12) < 0.35f) // tatters of moss
        for (std::size_t i = 0; i < tree.bends.size(); ++i) {
            const int n = static_cast<int>(i);
            if (Piece::rollOf(k.h, 60 + n) < 0.4f) continue;
            const auto [x, y] = tree.bends[i];
            for (int j = 0; j < 3; ++j) {
                const float mx = x + (static_cast<float>(j) - 1) * 1.3f;
                const float len = (3.0f + 4.5f * Piece::rollOf(k.h, 70 + 3 * n + j)) * s;
                p.line(c, mx, y, mx + 0.4f, y + len, 1.1f, j == 2 ? 0x4c5743 : 0x67735a, 0.9f);
            }
        }
    // Mist before the foot, which the nearer trees stand over again.
    const float mist = mistAt(p.m_.seed, k.x, k.y) * ramp(0.75f, 0.98f, p.amountAt(k.ground, k.x, k.y));
    if (mist > 0.05f) p.oval(c, k.x + 8 * (a - 0.5f), k.y - 1, 24, 6.5f, 0xc4c8c8, 0.60f * mist, true);
}

void deadForestInk(const Piece& p, Canvas& c, const Mark& k) {
    const float a = Piece::rollOf(k.h, 2), b = Piece::rollOf(k.h, 3), s = k.size;
    const Pen pen{p, c, k.x, k.y + 6};
    if (Piece::rollOf(k.h, 1) < 0.09f && s > 0.85f) {
        pen.paper(0.4f, -5, 3.4f, 5, 0xd9cdb0);
        pen(-3, 0, -2, -7);
        pen(3.6f, 0, 4.4f, -6);
        pen.bent({-2, -7}, {4.4f, -6}, -3);
        pen(-5, 0, 6, 0, 0.7f);
        pen(-0.2f, -5.6f, 2.6f, -5.2f, 0.6f);
        return;
    }
    const bool snapped = Piece::rollOf(k.h, 5) > 0.84f;
    const DeadTree tree = deadTreeOf(k.h, k.x, k.y + 6, (snapped ? 11 + 4 * a : 17 + 10 * a) * s, (3.0f + 0.8f * b) * s,
                                     snapped ? 1 : 4, snapped, !snapped && Piece::rollOf(k.h, 13) < 0.18f);
    // The boughs are one stroke each, the stem an outline.
    for (const auto& l : tree.boughs) p.line(c, l.x0, l.y0, l.x1, l.y1, 1.1f, kInk, 0.88f);
    for (const auto& l : tree.stem) p.line(c, l.x0, l.y0, l.x1, l.y1, l.width + 0.9f, kInk, 0.9f);
    for (const auto& l : tree.stem)
        if (l.width > 1.6f) p.line(c, l.x0 - 0.2f, l.y0, l.x1 - 0.2f, l.y1, l.width - 0.9f, 0xd3c6a8, 1);
    if (b < 0.3f) { // low mist
        pen(-9, 1.5f, 9, 1.5f, 0.45f);
        pen(-4, 4, 13, 4, 0.35f);
    }
}

// ---- Giant mushrooms

Rgb giantMushroomsGround(const Spot& s) {
    const float moss = ramp(0.5f, 0.78f, fbm(s.seed + 320, s.x / 30, s.y / 22));
    const float light = 1 + relief(s.seed + 323, s.x / 24, s.y / 24, 0.25f) * 0.5f;
    return lit(mix(s.base(0x54473a, 0x685a49, 0.14f), rgb(0x66693f), moss * 0.45f), light);
}

enum class Cap { Dome, Plate, Bell, Cone };

// How high a cap stands over its brim, 0..1, at a part of its half width.
float capProfile(Cap cap, float u) {
    u = std::min(1.0f, std::abs(u));
    switch (cap) {
    case Cap::Dome: return std::sqrt(1 - u * u);
    case Cap::Plate: return std::pow(1 - u * u * u * u, 0.6f);
    case Cap::Bell: return u < 0.72f ? 1 - 0.68f * std::pow(u / 0.72f, 2.6f) : 0.32f * std::sqrt((1 - u) / 0.28f);
    case Cap::Cone: return 1 - std::sqrt(u * u + 0.02f) * 0.99f + 0.14f;
    }
    return 0;
}

// A mushroom on (x, y): `rx` is half its cap, `high` where the brim is.
void mushroom(const Piece& p, Canvas& c, float x, float y, Cap cap, float rx, float high, float lean,
              std::uint32_t color, std::uint32_t h, bool spots) {
    if (p.m_.above)
        return p.topCap(c, x + lean, y, rx * (cap == Cap::Bell || cap == Cap::Cone ? 1.15f : 1.0f), color, h,
                        cap == Cap::Plate  ? 0.1f
                        : cap == Cap::Cone ? 1.0f
                                           : 0.5f,
                        spots);
    const float dome = rx * (cap == Cap::Dome ? 0.92f : cap == Cap::Plate ? 0.46f : cap == Cap::Bell ? 1.35f : 1.25f);
    const float under = rx * (cap == Cap::Plate ? 0.30f : 0.24f), cx = x + lean, cy = y - high;
    const float foot = std::max(1.6f, rx * (cap == Cap::Plate ? 0.36f : 0.44f));
    // The gills: a dark hollow under the brim, folds running to the stem.
    p.shaded(c, cx - rx, cy - under * 0.4f, cx + rx, cy + under + 1, 0x5d4a3c, [&](float px, float py) {
        const float u = (px - cx) / (rx * 0.95f), v = (py - cy) / under;
        const float inside = (1 - std::sqrt(u * u + v * v)) * under;
        if (inside <= -0.6f) return std::pair{0.0f, 0.0f};
        const float fold = noise(h + 7, 20 + u * rx / (0.7f + 0.5f * std::max(0.0f, v)), 1) - 0.5f;
        return std::pair{std::clamp(inside + 0.6f, 0.0f, 1.0f), edged(1.0f + 0.7f * fold - 0.2f * u, inside + 0.5f)};
    });
    bowedStem(p, c, x, y, high + 1, lean, -lean * 0.35f, foot, foot * 0.62f, 0xcdbd9e, rx > 5 ? high / 5.5f : 0);
    p.shaded(c, cx - rx - 1, cy - dome - 2, cx + rx + 1, cy + 2, color, [&](float px, float py) {
        const float u = (px - cx) / rx;
        if (std::abs(u) >= 1.05f) return std::pair{0.0f, 0.0f};
        const float wave = (noise(h, 30 + u * 2.4f, 2) - 0.5f) * rx * 0.10f;
        const float roof = cy - dome * capProfile(cap, u) + wave,
                    brim = cy + 0.5f - under * 0.35f * (1 - u * u) + wave * 0.5f;
        const float steep = cap == Cap::Plate ? 0.95f : 0.72f;
        const float inside = std::min({(py - roof) * steep, brim - py + 0.5f, (1.02f - std::abs(u)) * rx});
        const float cover = std::clamp(inside + 0.5f, 0.0f, 1.0f);
        if (cover <= 0) return std::pair{0.0f, 0.0f};
        const float down = std::clamp((py - cy + dome) / dome, 0.0f, 1.0f);
        const float side = u * 0.72f + (down - 0.5f) * 0.62f;
        float light =
            1.12f - 0.32f * side - 0.26f * ramp(0.2f, 0.9f, side) + 0.10f * (noise(h + 1, px / 2.4f, py / 2) - 0.5f);
        light -= 0.10f * ramp(0.42f, 0.6f, noise(h + 2, 40 + u / (0.35f + down) * 2.2f, 3)); // streaks from the top
        if (spots && inside > 1.2f) {
            const Cells wart = cells(h + 3, px / (rx * 0.62f), py / (rx * 0.42f));
            if (unitOf(wart.id >> 5) < 0.7f) light += 0.42f * ramp(0.42f, 0.62f, wart.edge);
        }
        return std::pair{cover, edged(light, inside)};
    });
}

std::uint32_t capColor(const Piece& p, const Mark& k) {
    const float roll = Piece::rollOf(k.h, 15);
    if (roll < 0.08f) return shade(0x91574a, 0.92 + 0.16 * Piece::rollOf(k.h, 6)); // dusty red
    if (roll < 0.13f) return shade(0x766577, 0.92 + 0.16 * Piece::rollOf(k.h, 6)); // and violet
    return roll < 0.55f ? p.leafOf(k, 0x80603f, 0x9c7c54, 0xb29a72) : p.leafOf(k, 0x9a7c49, 0xb19562, 0xbfa981);
}

Cap capOf(std::uint32_t h) {
    const float roll = Piece::rollOf(h, 14);
    return roll < 0.38f ? Cap::Dome : roll < 0.64f ? Cap::Plate : roll < 0.83f ? Cap::Bell : Cap::Cone;
}

void giantMushroomsMark(const Piece& p, Canvas& c, const Mark& k) {
    const float kind = Piece::rollOf(k.h, 1), a = Piece::rollOf(k.h, 2), b = Piece::rollOf(k.h, 3), s = k.size;
    const std::uint32_t color = capColor(p, k);
    const Cap cap = capOf(k.h);
    const float way = b < 0.5f ? -1.0f : 1.0f, x = k.x, y = k.y;
    const auto little = [&](float at, float down, int salt) {
        const float u = Piece::rollOf(k.h, salt), v = Piece::rollOf(k.h, salt + 1);
        if (p.m_.above) down *= 3; // not in a row
        mushroom(p, c, at, y + down, u < 0.6f ? Cap::Dome : Cap::Cone, (2.2f + 1.1f * u) * s, (2.6f + 3 * v) * s,
                 (v - 0.5f) * 1.6f, shade(color, 0.95 + 0.14 * v), k.h + static_cast<std::uint32_t>(salt), false);
    };
    if (kind < 0.24f || (s < 0.75f && kind < 0.5f)) { // a cluster of small ones
        p.footShadow(c, x, y, 6 * s);
        little(x - 3.6f * s, -1.4f, 80);
        little(x + 3.8f * s, -0.6f, 84);
        little(x + 0.2f * s, 1.2f, 88);
        return;
    }
    const bool giant = kind > 0.84f;
    const float slim = cap == Cap::Bell || cap == Cap::Cone ? 0.76f : cap == Cap::Plate ? 1.12f : 1.0f;
    const float rx = (giant ? 11.5f + 2.5f * a : 6.4f + 2.8f * a) * slim * s;
    const float high = (giant ? 17 + 6 * b : 8.5f + 7 * b) * s, lean = way * (0.5f + 2.2f * a) * s;
    p.footShadow(c, x, y, rx * 0.8f);
    mushroom(p, c, x, y, cap, rx, high, lean, color, k.h, cap == Cap::Dome && Piece::rollOf(k.h, 16) < 0.45f);
    if (giant || Piece::rollOf(k.h, 17) < 0.4f) little(x - way * (rx * 0.35f + 2.8f), 1.0f, 80);
    if (giant) little(x + way * (rx * 0.4f + 2.5f), 1.6f, 84);
}

void giantMushroomsInk(const Piece& p, Canvas& c, const Mark& k) {
    const Pen pen{p, c, k.x, k.y + 6};
    const auto draw = [&](float x, float y, Cap cap, float rx, float h) {
        const float dome = rx * (cap == Cap::Dome ? 0.9f : cap == Cap::Plate ? 0.45f : 1.3f), stem = rx * 0.2f + 0.4f;
        const std::uint32_t paper = 0xddcba2;
        p.shape(c, pen.x + x - stem - 0.6f, pen.y + y - h, pen.x + x + stem + 0.6f, pen.y + y, paper,
                [](float, float) { return 1.0f; });
        pen.bent({x - stem - 0.6f, y}, {x - stem, y - h}, 0.8f);
        pen.bent({x + stem + 0.6f, y}, {x + stem, y - h}, -0.8f);
        p.shape(c, pen.x + x - rx, pen.y + y - h - dome, pen.x + x + rx, pen.y + y - h + rx * 0.2f, paper,
                [&](float px, float py) {
                    const float u = (px - pen.x - x) / rx, up = pen.y + y - h - py;
                    const float in =
                        up > 0 ? dome * capProfile(cap, u) - up : up + rx * 0.2f * std::sqrt(std::max(0.0f, 1 - u * u));
                    return std::clamp(in + 0.5f, 0.0f, 1.0f);
                });
        constexpr int kParts = 12;
        for (int i = 0; i < kParts; ++i) {
            const auto across = [&](int n) { return -std::cos(3.14159f * static_cast<float>(n) / kParts); };
            const float u0 = across(i), u1 = across(i + 1);
            pen(x + rx * u0, y - h - dome * capProfile(cap, u0) * (std::abs(u0) > 0.99f ? 0 : 1), x + rx * u1,
                y - h - dome * capProfile(cap, u1) * (std::abs(u1) > 0.99f ? 0 : 1));
        }
        pen.bent({x - rx, y - h}, {x + rx, y - h}, rx * 0.22f);
        if (rx < 4) return;
        for (int i = -2; i <= 2; ++i) // gills
            if (i)
                pen(x + rx * 0.3f * static_cast<float>(i), y - h + 0.8f, x + rx * 0.2f * static_cast<float>(i),
                    y - h - rx * 0.12f, 0.5f);
        for (int i = 0; i < 2; ++i) { // shade on the right
            const float u = 0.5f + 0.2f * static_cast<float>(i), top = dome * capProfile(cap, u);
            pen(x + rx * u, y - h - top * 0.8f, x + rx * (u + 0.05f), y - h - top * 0.35f, 0.5f);
        }
    };
    const float a = Piece::rollOf(k.h, 2), b = Piece::rollOf(k.h, 3), way = b < 0.5f ? -1.0f : 1.0f;
    const Cap cap = capOf(k.h);
    const float rx = (6.2f + 2.6f * a) * (cap == Cap::Bell || cap == Cap::Cone ? 0.74f : 1.0f) * k.size;
    draw(0, 0, cap, rx, (7 + 6 * b) * k.size);
    if (Piece::rollOf(k.h, 4) < 0.5f) draw(way * (rx * 0.4f + 4), 1.5f, Cap::Dome, 2.8f * k.size, 3.4f * k.size);
}

// ---- Crystal fields

Rgb crystalFieldsGround(const Spot& s) {
    const float light = 1 + relief(s.seed + 330, s.x / 28, s.y / 21, 0.25f) * 0.65f;
    const float dust = ramp(0.5f, 0.8f, noise(s.seed + 333, s.x / 34, s.y / 24));
    return lit(mix(s.base(0x484c5c, 0x5b6072, 0.13f), rgb(0x6b6780), dust * 0.4f), light);
}

// A crystal's corners: its foot, where its tip begins, and the tip.
struct Crystal {
    std::array<Point, 3> foot, neck;
    Point tip;
};
// `turn`: how far it leans from upright, `fold`: where its front edge is, -1..1 across.
Crystal crystalOf(float x, float y, float w, float h, float turn, float fold, std::uint32_t id) {
    const float sx = std::sin(turn), cy = std::cos(turn);
    const auto at = [&](float across, float up) {
        return Point{x + across * cy + up * sx, y + across * sx * 0.6f - up * cy};
    };
    const float cut = h - w * (1.1f + 0.8f * Piece::rollOf(id, 1));
    return {{at(-w * 0.86f, 0), at(fold * w, 0.4f), at(w * 0.86f, 0)},
            {at(-w, cut + w * 0.25f), at(fold * w, cut - w * 0.25f), at(w, cut + w * 0.1f)},
            at((Piece::rollOf(id, 2) - 0.5f) * w * 0.7f, h)};
}

void crystal(const Piece& p, Canvas& c, const Crystal& f, std::uint32_t color, std::uint32_t id) {
    const std::array<Point, 6> edge = {f.foot[0], f.neck[0], f.tip, f.neck[2], f.foot[2], f.foot[1]};
    for (std::size_t i = 0; i < edge.size(); ++i) {
        const auto& [ax, ay] = edge[i];
        const auto& [bx, by] = edge[(i + 1) % edge.size()];
        p.line(c, ax, ay, bx, by, 2.0f, 0x2c2a42, 0.92f);
    }
    p.face(c, std::array<Point, 4>{f.neck[0], f.neck[1], f.foot[1], f.foot[0]}, color, 1.10f, id + 1);
    p.face(c, std::array<Point, 4>{f.neck[1], f.neck[2], f.foot[2], f.foot[1]}, color, 0.74f, id + 2);
    p.face(c, std::array<Point, 3>{f.neck[0], f.tip, f.neck[1]}, color, 1.38f, id + 3);
    p.face(c, std::array<Point, 3>{f.tip, f.neck[2], f.neck[1]}, color, 0.92f, id + 4);
    p.line(c, f.neck[1].first, f.neck[1].second, f.foot[1].first, f.foot[1].second, 0.8f, shade(color, 1.4), 0.55f);
}

// Splinters lying about.
void splinters(const Piece& p, Canvas& c, const Mark& k, float x, float y, float wide, std::uint32_t color, int count) {
    for (int i = 0; i < count; ++i) {
        const float r = Piece::rollOf(k.h, 90 + i),
                    sx = x + wide * (2 * (static_cast<float>(i) + r) / static_cast<float>(count) - 1);
        const float sy = y + 9 * (Piece::rollOf(k.h, 100 + i) - 0.5f),
                    h = (2.4f + 4.0f * Piece::rollOf(k.h, 110 + i)) * k.size;
        const std::uint32_t id = hashOf(k.h, i, 9);
        crystal(p, c,
                crystalOf(sx, sy, h * 0.34f, h, (p.m_.above ? kTurn : 2.4f) * (Piece::rollOf(id, 5) - 0.5f), 0.1f, id),
                color, id);
    }
}

// The crystals of one cluster, the farther ones first: they fan out from a common foot, the outer ones shorter.
template <typename Draw>
void cluster(const Mark& k, float w, float h, int count, bool above, const Draw& draw) {
    if (above) { // they lean out to all sides from the middle, where one stands up
        const float from = Piece::rollOf(k.h, 7) * kTurn;
        for (int i = 0; i <= count; ++i) {
            const float r = Piece::rollOf(k.h, 40 + i),
                        turn = from + kTurn * (static_cast<float>(i) + 0.5f * r) / static_cast<float>(count);
            const bool middle = i == count;
            const float x = k.x + (middle ? 0.0f : std::sin(turn) * w * 0.5f),
                        y = k.y + (middle ? w * 0.6f : -std::cos(turn) * w * 0.5f);
            const std::uint32_t id = hashOf(k.h, i, 5);
            draw(crystalOf(x, y, w * (middle ? 0.9f : 0.55f + 0.25f * r), middle ? w * 2.3f : h * (0.34f + 0.26f * r),
                           middle ? 0.3f * (r - 0.5f) : turn, 0.35f * (Piece::rollOf(id, 6) - 0.2f), id),
                 id);
        }
        return;
    }
    const float tilt = (Piece::rollOf(k.h, 7) - 0.5f) * 0.8f;
    for (int pass = 0; pass < count; ++pass) {
        // Back ones left and right, then the tall one, then short ones before it.
        const bool front = pass >= count - 2 && count > 3, tall = pass == count - (count > 3 ? 3 : 1);
        const float side = (pass & 1) == (k.h & 1 ? 1 : 0) ? 1.0f : -1.0f, r = Piece::rollOf(k.h, 40 + pass);
        const float t = tall ? 0.0f : side * (front ? 0.35f + 0.6f * r : 0.25f + 0.65f * r);
        const float part = tall    ? 1.0f
                           : front ? 0.34f + 0.16f * r
                                   : 0.92f - 0.50f * std::abs(t) - 0.22f * Piece::rollOf(k.h, 50 + pass);
        const float x = k.x + t * w * 1.6f, y = k.y + (front ? 1.8f : tall ? 0.0f : -1.6f);
        const std::uint32_t id = hashOf(k.h, pass, 5);
        draw(crystalOf(x, y, w * (tall ? 1.0f : 0.62f + 0.22f * r), h * part, tilt + t * 0.95f,
                       0.35f * (Piece::rollOf(id, 6) - 0.2f), id),
             id);
    }
}

void crystalFieldsMark(const Piece& p, Canvas& c, const Mark& k) {
    const float a = Piece::rollOf(k.h, 2), b = Piece::rollOf(k.h, 3), s = k.size;
    const bool alone = p.aloneIn(k);
    const float kind = alone ? 1.0f : Piece::rollOf(k.h, 1);
    // Each cluster in one color, amethyst in some stretches and blue in others.
    const float vein =
        ramp(0.52f, 0.66f, fbm(p.m_.seed + 336, k.x / 60, k.y / 60) + (Piece::rollOf(k.h, 11) - 0.5f) * 0.22f);
    const std::uint32_t color = packed(lit(mix(rgb(0x8a7a9f), rgb(0x8c9fb4), vein), 0.95f + 0.1f * a));
    if (kind < 0.30f) {
        if (s > 0.85f) splinters(p, c, k, k.x, k.y, 7, color, 2 + static_cast<int>(2 * a));
        return;
    }
    const bool big = kind > 0.72f && s > 0.85f;
    const float w = (big ? 4.4f + 1.3f * a : 2.7f + 1.1f * a) * s, h = (big ? 25 + 9 * b : 12 + 8 * b) * s;
    if (big) p.oval(c, k.x, k.y - 1, w * 5.2f, w * 2.5f, shade(color, 1.25), 0.38f, true);
    p.footShadow(c, k.x + 1, k.y + 0.5f, w * 2.2f);
    cluster(k, w, h,
            big        ? 7
            : a < 0.5f ? 4
                       : 5,
            p.m_.above, [&](const Crystal& f, std::uint32_t id) {
                crystal(p, c, f, shade(color, 0.94 + 0.12 * Piece::rollOf(id, 8)), id);
            });
    // Broken rock around the foot.
    for (int i = 0; i < (big ? 4 : 2); ++i) {
        if (p.m_.above) break;
        const float t = big ? (static_cast<float>(i) - 1.5f) * 0.9f : static_cast<float>(i) * 2.4f - 1.2f;
        const float r = (1.7f + 1.2f * Piece::rollOf(k.h, 80 + i)) * s;
        p.boulder(c, k.x + t * w, k.y + 2.4f - std::abs(t) * 0.7f, r * 1.25f, r * 0.8f, 0x626679,
                  k.h + 80 + static_cast<std::uint32_t>(i));
    }
    if (big) splinters(p, c, k, k.x, k.y + 5, w * 3, color, 3);
}

void crystalFieldsInk(const Piece& p, Canvas& c, const Mark& k) {
    const float a = Piece::rollOf(k.h, 2), b = Piece::rollOf(k.h, 3), s = k.size;
    const auto stroke = [&](const Point& from, const Point& to, float alpha = 0.9f) {
        p.line(c, from.first, from.second, to.first, to.second, 1.2f, kInk, alpha);
    };
    if (Piece::rollOf(k.h, 1) < 0.25f) { // loose splinters
        for (int i = 0; i < 3; ++i) {
            const float x = k.x + (static_cast<float>(i) - 1) * 6, y = k.y + 8 * (Piece::rollOf(k.h, 30 + i) - 0.5f);
            const float h = 3 + 4 * Piece::rollOf(k.h, 33 + i), lean = 3 * (Piece::rollOf(k.h, 36 + i) - 0.5f);
            if (p.m_.above) { // lying about any way, long and pointed
                const float turn = kTurn * Piece::rollOf(k.h, 36 + i), cs = std::cos(turn) * h * 0.8f,
                            sn = std::sin(turn) * h * 0.8f;
                const Point a{x - cs, y - sn}, b{x + cs, y + sn}, l{x - sn * 0.35f, y + cs * 0.35f},
                    q{x + sn * 0.35f, y - cs * 0.35f};
                stroke(a, l), stroke(l, b), stroke(b, q), stroke(q, a);
                continue;
            }

            stroke({x - 1.5f, y}, {x + lean, y - h});
            stroke({x + lean, y - h}, {x + 2, y + 0.4f});
        }
        return;
    }
    Mark foot = k;
    if (!p.m_.above) foot.y += 7;
    cluster(foot, (3.1f + 1.0f * a) * s, (15 + 8 * b) * s, 5, p.m_.above, [&](const Crystal& f, std::uint32_t id) {
        const std::uint32_t paper = 0xded3c4;
        p.face(c, std::array<Point, 4>{f.neck[0], f.neck[2], f.foot[2], f.foot[0]}, paper, 1.05f, id);
        p.face(c, std::array<Point, 3>{f.neck[0], f.tip, f.neck[2]}, paper, 1.05f, id);
        stroke(f.foot[0], f.neck[0]);
        stroke(f.neck[0], f.tip);
        stroke(f.tip, f.neck[2]);
        stroke(f.neck[2], f.foot[2]);
        if (std::abs(f.foot[2].first - f.foot[0].first) < 5) { // too narrow for all its edges
            stroke(f.tip, f.foot[1], 0.55f);
            return;
        }
        stroke(f.tip, f.neck[1], 0.65f);
        stroke(f.neck[1], f.foot[1], 0.65f);
        stroke(f.neck[0], f.neck[1], 0.65f);
        stroke(f.neck[1], f.neck[2], 0.65f);
    });
}

} // namespace

const Art kEnchantedForest = [] {
    Art a;
    a.ground = enchantedForestGround;
    a.mark = enchantedForestMark;
    a.spacing = {15.5f, 1.0f};
    a.tint = 0x9dbba6;
    a.ink = enchantedForestInk;
    a.inkSpacing = {21.0f, 1.0f};
    a.room = 9;
    a.glades = true;
    return a;
}();
const Art kDeadForest = [] {
    Art a;
    a.ground = deadForestGround;
    a.mark = deadForestMark;
    a.spacing = {22.0f, 1.0f};
    a.tint = 0xa9a093;
    a.ink = deadForestInk;
    a.inkSpacing = {25.0f, 1.0f};
    a.room = 9;
    a.glades = true;
    return a;
}();
const Art kGiantMushrooms = [] {
    Art a;
    a.ground = giantMushroomsGround;
    a.mark = giantMushroomsMark;
    a.spacing = {15.0f, 1.0f};
    a.tint = 0xc0a07e;
    a.ink = giantMushroomsInk;
    a.inkSpacing = {24.0f, 0.95f};
    a.room = 9;
    a.glades = true;
    return a;
}();
const Art kCrystalFields = [] {
    Art a;
    a.ground = crystalFieldsGround;
    a.mark = crystalFieldsMark;
    a.spacing = {25.0f, 0.85f};
    a.tint = 0xb3aabf;
    a.ink = crystalFieldsInk;
    a.inkSpacing = {36.0f, 0.9f};
    a.room = 14;
    return a;
}();

} // namespace dnd::paint
