// What else stands on the ground, as seen from straight above (#263): stones, mesas, volcanoes, dunes, tufts of grass
// and the like, painted and on parchment. The trees and the mountains are in world_paint_above.cpp.
#include "core/world_paint_piece.h"

namespace dnd::paint {

namespace {
constexpr float kTurn = 6.2831853f;
constexpr float kDarkX = 0.62f, kDarkY = 0.70f; // away from the light

// An uneven round with flat faces: which face a place is on and how far out, 1 at its edge.
struct Faces {
    static constexpr int kMost = 9;
    int n;
    std::array<float, kMost> x{}, y{};
    Faces(float r, std::uint32_t h) : n(6 + static_cast<int>(Piece::rollOf(h, 171) * 2.99f)) {
        const float from = Piece::rollOf(h, 172) * kTurn;
        for (int i = 0; i < n; ++i) {
            const float turn = from + kTurn * (static_cast<float>(i) + 0.6f * (Piece::rollOf(h, 173 + i) - 0.5f)) /
                                          static_cast<float>(n);
            const float far = r * (0.80f + 0.30f * Piece::rollOf(h, 183 + i));
            x[static_cast<std::size_t>(i)] = std::cos(turn) * far;
            y[static_cast<std::size_t>(i)] = std::sin(turn) * far;
        }
    }
    // How far out, and how much the face there looks away from the light, -1 to 1.
    std::pair<float, float> at(float dx, float dy) const {
        for (int i = 0; i < n; ++i) {
            const auto p = static_cast<std::size_t>(i), q = static_cast<std::size_t>((i + 1) % n);
            const float whole = x[p] * y[q] - y[p] * x[q];
            const float a = (dx * y[q] - dy * x[q]) / whole, b = (x[p] * dy - y[p] * dx) / whole;
            if (a < 0 || b < 0) continue;
            const float ox = y[q] - y[p], oy = x[p] - x[q];
            return {a + b, (ox * kDarkX + oy * kDarkY) / std::sqrt(ox * ox + oy * oy + 0.0001f)};
        }
        return {0, 0};
    }
};
} // namespace

void Piece::topShadow(Canvas& c, float x, float y, float r, float tall, std::uint32_t color, float a) const {
    oval(c, x + tall * kDarkX, y + tall * kDarkY, r * 1.12f, r * 1.12f, color, a, true);
    if (tall > r * 0.6f)
        oval(c, x + tall * 0.5f * kDarkX, y + tall * 0.5f * kDarkY, r * 1.1f, r * 1.1f, color, a, true);
}

void Piece::topStone(Canvas& c, float x, float y, float r, std::uint32_t rock, std::uint32_t h, const Stone& of) const {
    topShadow(c, x, y, r, r * 0.45f + of.tall, of.shadow, 0.55f);
    const Faces faces(r, h);
    shaded(c, x - r * 1.2f - 1, y - r * 1.2f - 1, x + r * 1.2f + 1, y + r * 1.2f + 1, rock, [&](float px, float py) {
        const float dx = px - x + (noise(h + 1, px / 3, py / 3) - 0.5f) * std::min(2.4f, r * 0.25f),
                    dy = py - y + (noise(h + 2, px / 3, py / 3) - 0.5f) * std::min(2.4f, r * 0.25f);
        const auto [out, away] = faces.at(dx, dy);
        const float inside = (1 - out) * r * 0.9f, cover = std::clamp(inside + 0.5f, 0.0f, 1.0f);
        if (cover <= 0) return std::pair{0.0f, 0.0f};
        const bool top = out < of.flat;
        float light = top ? 1.13f : 0.96f - 0.34f * away;
        if (of.layers && !top) // the edges of its layers, like steps
            light -= 0.16f * ramp(0.30f, 0.10f, std::abs(out * r / 2.6f - std::floor(out * r / 2.6f) - 0.5f));
        light -= 0.20f * std::clamp(1.0f - std::abs(out - of.flat) * r, 0.0f, 1.0f) * (away > 0 ? 1.0f : -0.4f);
        light += (noise(h + 3, px / 1.9f, py / 1.9f) - 0.5f) * 0.15f;
        return std::pair{cover, kEdgeLight + (light - kEdgeLight) * ramp(0.2f, 1.3f, inside)};
    });
    if (of.snow <= 0) return;
    shaded(c, x - r * 1.2f, y - r * 1.2f, x + r * 1.2f, y + r * 1.2f, 0xf1f5f8, [&](float px, float py) {
        const auto [out, away] = faces.at(px - x, py - y);
        const float lies =
            0.30f + 0.7f * of.snow - 0.22f * away - out + (noise(h + 4, px / 2.5f, py / 2.5f) - 0.5f) * 0.4f;
        return std::pair{ramp(0, 0.12f, lies), 1.0f - 0.12f * std::max(0.0f, away)};
    });
}

void Piece::topHeap(Canvas& c, float x, float y, float r, std::uint32_t color, std::uint32_t h, float straw) const {
    topShadow(c, x, y, r, r * 0.5f, 0x2a2014, 0.5f);
    const float off = (rollOf(h, 171) - 0.5f) * 0.3f, up = (rollOf(h, 172) - 0.5f) * 0.3f;
    shaded(c, x - r * 1.2f, y - r * 1.2f, x + r * 1.2f, y + r * 1.2f, color, [&](float px, float py) {
        const float dx = (px - x) / r, dy = (py - y) / r, d = std::sqrt(dx * dx + dy * dy) + 0.001f;
        const float edge = 0.95f + 0.25f * (noise(h, 9 + dx / d * 2.2f, 9 + dy / d * 2.2f) - 0.5f);
        const float inside = (edge - d) * r, cover = std::clamp(inside + 0.5f, 0.0f, 1.0f);
        if (cover <= 0) return std::pair{0.0f, 0.0f};
        // From its top, a little off the middle.
        const float tx = dx - off, ty = dy - up, t = std::sqrt(tx * tx + ty * ty) + 0.05f;
        const float side = (tx * kDarkX + ty * kDarkY) / t * std::min(1.0f, t * 3);
        const float grain = noise(h + 5, 30 + std::atan2(ty, tx) * (3 + r * 0.6f), t * 1.5f) - 0.5f;
        const float light = 1.02f - 0.26f * side + grain * straw;
        return std::pair{cover, kEdgeLight + (light - kEdgeLight) * ramp(0.1f, 1.2f, inside)};
    });
}

void Piece::topVolcano(Canvas& c, float x, float y, float r, float mouth, std::uint32_t rock, bool hot,
                       std::uint32_t h) const {
    topShadow(c, x, y, r * 0.95f, r * 0.3f, 0x140f0e, 0.6f);
    const float many = 11 + std::floor(5 * rollOf(h, 174));
    shaded(c, x - r * 1.3f, y - r * 1.3f, x + r * 1.3f, y + r * 1.3f, rock, [&](float px, float py) {
        const float dx = px - x, dy = py - y, d = std::sqrt(dx * dx + dy * dy) + 0.001f, cs = dx / d, sn = dy / d;
        const float lobe = noise(h, 9 + cs * 2.2f, 9 + sn * 2.2f) - 0.5f;
        const float edge = r * (0.96f + 0.34f * lobe) + (noise(h + 1, px / 3, py / 3) - 0.5f) * 1.6f;
        const float inside = edge - d, cover = std::clamp(inside + 0.5f, 0.0f, 1.0f);
        if (cover <= 0) return std::pair{0.0f, 0.0f};
        const float side = cs * kDarkX + sn * kDarkY;
        const float rim = mouth * (1 + 0.2f * (noise(h + 3, 20 + cs * 1.8f, 20 + sn * 1.8f) - 0.5f));
        if (d < rim) // its hollow lies in shade on the side to the light
            return std::pair{1.0f, 0.46f + 0.34f * side * ramp(0, rim, d) + 0.12f * ramp(rim * 0.5f, rim, d)};
        // Gullies washed out down its sides, deeper toward the foot, each a little bent.
        const float down = (d - rim) / std::max(1.0f, edge - rim);
        const float at =
            (std::atan2(sn, cs) / kTurn + 1) * many + 1.1f * (noise(h + 4, 20 + cs * 3, 20 + sn * 3 + d / 9) - 0.5f);
        const float rib = std::abs(at - std::floor(at) - 0.5f) * 2;
        float light = 1.06f - 0.46f * side - 0.30f * ramp(0.30f, 0.0f, rib) * ramp(0.1f, 0.55f, down) +
                      (noise(h + 5, px / 1.9f, py / 1.9f) - 0.5f) * 0.12f;
        light += 0.30f * ramp(2.4f, 0.8f, d - rim) * (side < 0.3f ? 1.0f : 0.3f);
        return std::pair{cover, kEdgeLight + (light - kEdgeLight) * ramp(0.2f, 1.6f, inside)};
    });
    if (!hot) return;
    oval(c, x, y, mouth * 1.5f, mouth * 1.5f, 0xd86a2c, 0.30f, true);
    oval(c, x, y, mouth * 0.62f, mouth * 0.62f, 0x9c4420, 1);
    oval(c, x, y, mouth * 0.36f, mouth * 0.36f, 0xe08a3a, 0.9f);
}

// Lava from (x, y) outward, winding, thinner as it goes.
void Piece::topLava(Canvas& c, float x, float y, float turn, float width, float length, std::uint32_t h) const {
    constexpr int kParts = 14;
    std::array<Vec, kParts + 1> at{};
    at[0] = {x, y};
    float way = turn;
    for (int i = 1; i <= kParts; ++i) {
        const auto n = static_cast<std::size_t>(i);
        way = turn + (noise(h + 41, static_cast<float>(i) / 2.6f, 3) - 0.5f) * 2.4f *
                         std::min(1.0f, 0.2f * static_cast<float>(i));
        at[n] = {at[n - 1].x + std::cos(way) * length / kParts, at[n - 1].y + std::sin(way) * length / kParts};
    }
    const auto pass = [&](std::uint32_t color, float more, float a, int parts) {
        for (int i = 1; i <= parts; ++i) {
            const auto n = static_cast<std::size_t>(i);
            const float wide = width * (1 - 0.62f * static_cast<float>(i) / kParts) + more;
            if (wide > 0.2f && amountAt(Ground::Volcanic, at[n].x, at[n].y) > 0.35f)
                line(c, at[n - 1].x, at[n - 1].y, at[n].x, at[n].y, wide, color, a);
        }
    };
    pass(0x241c1a, 1.9f, 1, kParts);
    pass(0x9c4420, 0, 1, kParts);
    pass(0xd67c34, -0.5f, 0.6f, kParts * 3 / 5);
}

// A dune the wind has made: a long back rising to a curved crest, and a steep face behind it in the shade, between two
// horns. The wind blows away from the light, more or less.
void Piece::topDune(Canvas& c, float x, float y, float W, std::uint32_t sand, std::uint32_t dark,
                    std::uint32_t h) const {
    const float turn = 0.85f + 1.1f * (noise(m_.seed + 71, x / 160, y / 160) - 0.5f) + 0.5f * (rollOf(h, 174) - 0.5f);
    const float cs = std::cos(turn), sn = std::sin(turn), skew = (rollOf(h, 175) - 0.5f) * 0.5f;
    const float reach = W * 1.15f;
    const auto at = [&](float px, float py) { // along the wind and across it, by its size, and where the crest is there
        const float dx = px - x + (noise(h + 1, px / 9, py / 9) - 0.5f) * W * 0.22f,
                    dy = py - y + (noise(h + 2, px / 9, py / 9) - 0.5f) * W * 0.22f;
        const float u = (dx * cs + dy * sn) / W, v = (dy * cs - dx * sn) / W;
        return std::array<float, 3>{u, v, -0.05f + 0.55f * v * v + skew * v * 0.4f};
    };
    const auto each = [&](std::uint32_t color, const auto& cover) {
        shape(c, x - reach, y - reach, x + reach, y + reach, color, [&](float px, float py) {
            const auto [u, v, crest] = at(px, py);
            const float in = 1 - v * v;
            return in <= 0 ? 0.0f : cover(u, v, crest, in);
        });
    };
    each(dark, [&](float u, float, float crest, float in) { // the shade it throws, and its steep face
        const float over = u - crest, face = 0.40f * in;
        return over < 0 ? 0.0f
                        : 0.62f * std::clamp(over * W + 0.5f, 0.0f, 1.0f) * ramp(face, face * 0.45f, over) *
                              ramp(0, 0.2f, in);
    });
    each(sand, [&](float u, float, float crest, float in) {
        const float under = crest - u, back = 0.75f * in;
        return under < -0.5f / W ? 0.0f
                                 : 0.9f * std::clamp(under * W + 0.5f, 0.0f, 1.0f) * ramp(back, back * 0.15f, under) *
                                       ramp(0, 0.25f, in);
    });
    each(dark, [&](float u, float, float crest, float in) { // the crest's own line
        return 0.75f * std::clamp(1.05f - std::abs(u - crest) * W, 0.0f, 1.0f) * ramp(0.05f, 0.4f, in);
    });
}

// Blades of grass around one foot, their tips to all sides.
void Piece::topTuft(Canvas& c, float x, float y, float r, std::uint32_t dark, std::uint32_t light,
                    std::uint32_t h) const {
    oval(c, x + r * 0.25f, y + r * 0.3f, r * 0.9f, r * 0.9f, shade(dark, 0.5), 0.34f, true);
    const int n = 7 + static_cast<int>(rollOf(h, 171) * 3.99f);
    const float from = rollOf(h, 172) * kTurn;
    for (int pass = 0; pass < 2; ++pass)
        for (int i = 0; i < n; ++i) {
            const float turn =
                from + kTurn * (static_cast<float>(i) + 0.7f * rollOf(h, 60 + i)) / static_cast<float>(n);
            const float len = r * (0.65f + 0.5f * rollOf(h, 70 + i)), bend = turn + (rollOf(h, 80 + i) - 0.5f) * 0.9f;
            const float o = pass == 0 ? 0.5f : 0.0f, mx = x + std::cos(turn) * len * 0.5f,
                        my = y + std::sin(turn) * len * 0.5f;
            const float ex = mx + std::cos(bend) * len * 0.5f, ey = my + std::sin(bend) * len * 0.5f;
            const bool shady = std::cos(turn) * kDarkX + std::sin(turn) * kDarkY > 0.35f;
            const std::uint32_t color = pass == 0 ? dark : shady ? shade(light, 0.84) : light;
            line(c, x + o, y + o, mx + o, my + o, pass == 0 ? 1.3f : 1.0f, color, pass == 0 ? 0.6f : 0.9f);
            line(c, mx + o, my + o, ex + o, ey + o, pass == 0 ? 1.1f : 0.7f, color, pass == 0 ? 0.6f : 0.9f);
        }
}

void Piece::topStump(Canvas& c, float x, float y, float r, std::uint32_t wood, std::uint32_t h) const {
    topShadow(c, x, y, r, r * 0.5f, 0x1c1610, 0.5f);
    for (int pass = 0; pass < 2; ++pass)
        for (int i = 0; i < 5; ++i) { // its roots
            const float turn = kTurn * (static_cast<float>(i) + 0.7f * rollOf(h, 60 + i)) / 5,
                        len = r * (1.3f + 0.6f * rollOf(h, 70 + i));
            line(c, x, y, x + std::cos(turn) * len, y + std::sin(turn) * len, r * 0.5f + (pass == 0 ? 1.4f : 0.0f),
                 pass == 0 ? shade(wood, 0.4) : shade(wood, 0.86), 1);
        }
    shaded(c, x - r - 1, y - r - 1, x + r + 1, y + r + 1, wood, [&](float px, float py) {
        const float d = std::hypot(px - x, py - y), inside = r - d;
        const float ring = std::abs(d / 1.1f - std::floor(d / 1.1f) - 0.5f);
        const float light = inside < 1 ? 0.72f : 1.30f - 0.30f * ramp(0.3f, 0.1f, ring);
        return std::pair{std::clamp(inside + 0.5f, 0.0f, 1.0f), light + (noise(h, px, py) - 0.5f) * 0.2f};
    });
}

// A mushroom's cap. `peak`: how pointed, 0 flat to 1.
void Piece::topCap(Canvas& c, float x, float y, float r, std::uint32_t color, std::uint32_t h, float peak,
                   bool spots) const {
    topShadow(c, x, y, r, r * 0.5f, 0x17110c, 0.62f);
    shaded(c, x - r * 1.15f, y - r * 1.15f, x + r * 1.15f, y + r * 1.15f, color, [&](float px, float py) {
        const float dx = (px - x) / r, dy = (py - y) / r, d = std::sqrt(dx * dx + dy * dy) + 0.001f, cs = dx / d,
                    sn = dy / d;
        const float edge = 0.97f + 0.16f * (noise(h, 9 + cs * 2.4f, 9 + sn * 2.4f) - 0.5f);
        const float inside = (edge - d) * r, cover = std::clamp(inside + 0.5f, 0.0f, 1.0f);
        if (cover <= 0) return std::pair{0.0f, 0.0f};
        const float side = (cs * kDarkX + sn * kDarkY) * (peak + (1 - peak) * d * d);
        float light = 1.08f - 0.36f * side + 0.08f * (noise(h + 1, px / 2, py / 2) - 0.5f);
        light -= 0.13f * ramp(0.45f, 0.65f, noise(h + 2, 40 + std::atan2(sn, cs) * 3.4f, 3)) *
                 ramp(0.25f, 0.8f, d); // streaks
        light += 0.12f * ramp(0.30f, 0.05f, d);
        if (peak < 0.2f) light -= 0.14f * ramp(0.10f, 0.02f, std::abs(d - 0.62f)); // a plate's ring
        if (spots && inside > 1.2f) {
            const Cells wart = cells(h + 3, px / (r * 0.5f), py / (r * 0.5f));
            if (unitOf(wart.id >> 5) < 0.7f) light += 0.42f * ramp(0.42f, 0.62f, wart.edge);
        }
        return std::pair{cover, kEdgeLight + (light - kEdgeLight) * ramp(0.2f, 1.4f, inside)};
    });
}

// Splinters of rock leaning out to all sides.
void Piece::topShards(Canvas& c, float x, float y, float r, std::uint32_t rock, std::uint32_t h) const {
    topShadow(c, x, y, r * 0.8f, r * 0.4f, 0x17110f, 0.5f);
    const int n = 4 + static_cast<int>(rollOf(h, 171) * 2.99f);
    const float from = rollOf(h, 172) * kTurn;
    for (int i = 0; i < n; ++i) {
        const float turn = from + kTurn * (static_cast<float>(i) + 0.5f * rollOf(h, 60 + i)) / static_cast<float>(n);
        const float len = r * (0.65f + 0.45f * rollOf(h, 70 + i)), wide = r * (0.24f + 0.10f * rollOf(h, 80 + i));
        const float cs = std::cos(turn), sn = std::sin(turn), side = -sn * kDarkX + cs * kDarkY;
        shaded(c, x - len - 1, y - len - 1, x + len + 1, y + len + 1, rock, [&](float px, float py) {
            const float u = ((px - x) * cs + (py - y) * sn) / len, v = (py - y) * cs - (px - x) * sn;
            const float half = wide * std::min(1.0f, 0.55f + 1.6f * u) * std::min(1.0f, (1 - u) * 2.2f);
            const float inside = std::min(half - std::abs(v), u * len + wide * 0.6f);
            const float light = 1.0f - (v > 0 ? 0.30f : -0.30f) * side - 0.18f * (cs * kDarkX + sn * kDarkY);
            return std::pair{std::clamp(inside + 0.5f, 0.0f, 1.0f),
                             kEdgeLight + (light - kEdgeLight) * ramp(0.1f, 1.1f, inside)};
        });
    }
}

// Smoke or steam drifting off with the wind, wider and thinner as it goes.
void Piece::topSmoke(Canvas& c, float x, float y, float length, float wide, std::uint32_t color, float a,
                     std::uint32_t h) const {
    constexpr int kPuffs = 14;
    for (int i = 0; i < kPuffs; ++i) {
        const float t = static_cast<float>(i) / (kPuffs - 1), r = wide * (0.7f + 1.5f * t);
        const float side = (noise(h + 31, t * 3.2f, 6) - 0.5f) * wide * 3 * t;
        oval(c, x + t * length * 0.85f + side * 0.5f, y - t * length * 0.5f + side * 0.85f, r, r, color,
             a * (1 - t * 0.85f), true);
    }
}

// ---- On parchment

void Piece::inkTuft(Canvas& c, float x, float y, float r, std::uint32_t h, float a) const {
    const float from = rollOf(h, 172) * kTurn;
    for (int i = 0; i < 6; ++i) {
        const float turn = from + kTurn * (static_cast<float>(i) + 0.5f * rollOf(h, 60 + i)) / 6, cs = std::cos(turn),
                    sn = std::sin(turn);
        const float len = r * (0.75f + 0.4f * rollOf(h, 70 + i));
        line(c, x + cs * r * 0.25f, y + sn * r * 0.25f, x + cs * len, y + sn * len, 1.15f, kInk, a);
    }
}

// A stone or a mesa: its outline, a flat top or edges running up to a point, strokes on the dark side.
void Piece::inkStone(Canvas& c, float x, float y, float r, float flat, std::uint32_t paper, std::uint32_t h) const {
    const Faces f(r, h);
    shape(c, x - r * 1.2f, y - r * 1.2f, x + r * 1.2f, y + r * 1.2f, paper,
          [&](float px, float py) { return std::clamp((1 - f.at(px - x, py - y).first) * r + 0.5f, 0.0f, 1.0f); });
    for (int i = 0; i < f.n; ++i) {
        const auto p = static_cast<std::size_t>(i), q = static_cast<std::size_t>((i + 1) % f.n);
        const Vec a{f.x[p], f.y[p]}, b{f.x[q], f.y[q]};
        line(c, x + a.x, y + a.y, x + b.x, y + b.y, 1.3f, kInk, 0.9f);
        if (flat > 0.1f)
            line(c, x + a.x * flat, y + a.y * flat, x + b.x * flat, y + b.y * flat, 1.1f, kInk, 0.7f);
        else if (i % 2 == 0)
            line(c, x + a.x, y + a.y, x, y, 1.0f, kInk, 0.65f);
        const float ox = b.y - a.y, oy = a.x - b.x;
        if ((ox * kDarkX + oy * kDarkY) / std::sqrt(ox * ox + oy * oy + 0.001f) < 0.25f) continue;
        const int strokes = std::max(2, static_cast<int>(std::hypot(ox, oy) / 2.8f));
        for (int n = 0; n < strokes; ++n) {
            const float t = (static_cast<float>(n) + 0.5f) / static_cast<float>(strokes), sx = a.x + (b.x - a.x) * t,
                        sy = a.y + (b.y - a.y) * t;
            const float to = std::max(flat, 0.35f) + 0.05f;
            line(c, x + sx, y + sy, x + sx * to, y + sy * to, 0.95f, kInk, 0.6f);
        }
    }
}

// A volcano or a vent: strokes down its sides from the crater, more of them in the shade.
void Piece::inkVolcano(Canvas& c, float x, float y, float r, float mouth, std::uint32_t paper, std::uint32_t h) const {
    oval(c, x, y, r * 0.95f, r * 0.95f, paper, 1);
    const int n = static_cast<int>(r * 1.7f);
    for (int i = 0; i < n; ++i) {
        const float turn = kTurn * static_cast<float>(i) / static_cast<float>(n), cs = std::cos(turn),
                    sn = std::sin(turn);
        const bool dark = cs * kDarkX + sn * kDarkY > 0.05f;
        if (!dark && i % 2) continue;
        const float from = dark ? mouth + 1.2f : mouth + (r - mouth) * 0.45f,
                    to = r * (0.80f + 0.25f * rollOf(h, 60 + i));
        line(c, x + cs * from, y + sn * from, x + cs * to, y + sn * to, 1.05f, kInk, dark ? 0.8f : 0.6f);
    }
    float ox = x + mouth, oy = y;
    for (int i = 1; i <= 12; ++i) {
        const float turn = kTurn * static_cast<float>(i) / 12, far = mouth * (0.9f + 0.2f * rollOf(h, 90 + i % 12));
        const float ex = i == 12 ? x + mouth : x + std::cos(turn) * far, ey = i == 12 ? y : y + std::sin(turn) * far;
        line(c, ox, oy, ex, ey, 1.3f, kInk, 0.9f);
        ox = ex, oy = ey;
    }
    oval(c, x + mouth * 0.1f, y + mouth * 0.1f, mouth * 0.45f, mouth * 0.45f, kInk, 0.75f);
}

void Piece::inkPalm(Canvas& c, float x, float y, float r, std::uint32_t paper, std::uint32_t h) const {
    const float from = rollOf(h, 172) * kTurn;
    oval(c, x, y, r * 0.7f, r * 0.7f, paper, 0.9f);
    for (int i = 0; i < 8; ++i) {
        const float turn = from + kTurn * (static_cast<float>(i) + 0.3f * rollOf(h, 60 + i)) / 8,
                    len = r * (0.85f + 0.3f * rollOf(h, 70 + i));
        const float mx = x + std::cos(turn) * len * 0.6f, my = y + std::sin(turn) * len * 0.6f;
        const float ex = x + std::cos(turn + 0.3f) * len, ey = y + std::sin(turn + 0.3f) * len;
        line(c, x, y, mx, my, 1.7f, kInk, 0.9f);
        line(c, mx, my, ex, ey, 1.2f, kInk, 0.85f);
        const float bx = mx + std::cos(turn + 1.0f) * len * 0.24f, by = my + std::sin(turn + 1.0f) * len * 0.24f;
        line(c, mx, my, bx, by, 0.9f, kInk, 0.6f);
    }
}

void Piece::inkBare(Canvas& c, float x, float y, float r, std::uint32_t h) const {
    const float from = rollOf(h, 172) * kTurn;
    const int n = 5 + static_cast<int>(rollOf(h, 171) * 1.99f);
    for (int i = 0; i < n; ++i) {
        const float turn = from + kTurn * (static_cast<float>(i) + 0.6f * rollOf(h, 60 + i)) / static_cast<float>(n),
                    len = r * (0.75f + 0.35f * rollOf(h, 70 + i));
        const float mx = std::cos(turn) * len * 0.5f, my = std::sin(turn) * len * 0.5f,
                    bend = turn + (rollOf(h, 80 + i) - 0.5f) * 0.8f;
        line(c, x, y, x + mx, y + my, 1.9f, kInk, 0.9f);
        line(c, x + mx, y + my, x + mx + std::cos(bend) * len * 0.5f, y + my + std::sin(bend) * len * 0.5f, 1.2f, kInk,
             0.88f);
        for (const float way : {-0.7f, 0.6f})
            line(c, x + mx, y + my, x + mx + std::cos(turn + way) * len * 0.34f,
                 y + my + std::sin(turn + way) * len * 0.34f, 1.0f, kInk, 0.8f);
    }
}

// A dune's crest: a curved line with short strokes down its steep side.
void Piece::inkDune(Canvas& c, float x, float y, float W, std::uint32_t h) const {
    const float turn = 0.85f + 0.7f * (rollOf(h, 174) - 0.5f), cs = std::cos(turn), sn = std::sin(turn);
    const auto at = [&](float v, float off) {
        const float u = -0.05f + 0.55f * v * v + off;
        return Vec{x + (u * cs - v * sn) * W, y + (u * sn + v * cs) * W};
    };
    constexpr int kParts = 12;
    for (int i = 0; i < kParts; ++i) {
        const float v = 1.8f * static_cast<float>(i) / kParts - 0.9f, w = v + 1.8f / kParts;
        const Vec a = at(v, 0), b = at(w, 0), e = at(v, 0.26f * (1 - v * v));
        line(c, a.x, a.y, b.x, b.y, 1.15f, kInk, 0.75f);
        if (i % 2 && std::abs(v) < 0.75f) line(c, a.x, a.y, e.x, e.y, 0.9f, kInk, 0.5f);
    }
}

} // namespace dnd::paint
