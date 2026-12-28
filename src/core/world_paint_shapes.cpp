// The painted maps' little pictures that several terrains share: trees, mountains, hills, grass.
#include "core/world_paint_piece.h"

namespace dnd::paint {

void Piece::shape(Canvas& c, float x0, float y0, float x1, float y1, std::uint32_t color,
                  const std::function<float(float, float)>& cover) const {
    const int ax = std::max(r_.x, floorOf(x0)), bx = std::min(r_.x + r_.w, floorOf(x1) + 1);
    const int ay = std::max(r_.y, floorOf(y0)), by = std::min(r_.y + r_.h, floorOf(y1) + 1);
    for (int y = ay; y < by; ++y)
        for (int x = ax; x < bx; ++x) {
            const float a = cover(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f);
            if (a > 0) c.blend(x - r_.x, y - r_.y, color, a);
        }
}

void Piece::line(Canvas& c, float x0, float y0, float x1, float y1, float width, std::uint32_t color, float a) const {
    const float dx = x1 - x0, dy = y1 - y0, len = std::max(0.0001f, dx * dx + dy * dy), r = width / 2 + 1;
    shape(c, std::min(x0, x1) - r, std::min(y0, y1) - r, std::max(x0, x1) + r, std::max(y0, y1) + r, color,
          [&](float x, float y) {
              const float t = std::clamp(((x - x0) * dx + (y - y0) * dy) / len, 0.0f, 1.0f);
              const float ex = x - x0 - dx * t, ey = y - y0 - dy * t;
              return a * std::clamp(width / 2 + 0.5f - std::sqrt(ex * ex + ey * ey), 0.0f, 1.0f);
          });
}

void Piece::oval(Canvas& c, float cx, float cy, float rx, float ry, std::uint32_t color, float a, bool soft) const {
    shape(c, cx - rx - 1, cy - ry - 1, cx + rx + 1, cy + ry + 1, color, [&](float x, float y) {
        const float ex = (x - cx) / rx, ey = (y - cy) / ry, d = std::sqrt(ex * ex + ey * ey);
        return soft ? a * ramp(1, 0, d) : a * std::clamp((1 - d) * std::min(rx, ry) + 0.5f, 0.0f, 1.0f);
    });
}

void Piece::triangle(Canvas& c, float x0, float x1, float topX, float topY, float foot, std::uint32_t color,
                     float a) const {
    shape(c, std::min(x0, topX) - 1, topY - 1, std::max(x1, topX) + 1, foot + 1, color, [&](float x, float y) {
        const float t = (y - topY) / (foot - topY);
        if (t < 0 || t > 1) return 0.0f;
        const float l = topX + (x0 - topX) * t, r = topX + (x1 - topX) * t;
        return a * std::clamp(std::min(x - l, r - x) + 0.5f, 0.0f, 1.0f);
    });
}

void Piece::shaded(Canvas& c, float x0, float y0, float x1, float y1, std::uint32_t color,
                   const std::function<std::pair<float, float>(float, float)>& look) const {
    const int ax = std::max(r_.x, floorOf(x0)), bx = std::min(r_.x + r_.w, floorOf(x1) + 1);
    const int ay = std::max(r_.y, floorOf(y0)), by = std::min(r_.y + r_.h, floorOf(y1) + 1);
    for (int y = ay; y < by; ++y)
        for (int x = ax; x < bx; ++x) {
            const auto [a, light] = look(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f);
            if (a > 0) c.blend(x - r_.x, y - r_.y, shade(color, std::clamp(light, 0.28f, 1.5f)), a);
        }
}

void Piece::footShadow(Canvas& c, float x, float y, float w) const {
    if (m_.above) return crownShadow(c, x, y, w * 0.85f);
    oval(c, x + w * 0.55f, y + 0.4f, w * 1.25f, std::max(1.8f, w * 0.38f), 0x1c2410, 0.5f, true);
}

void Piece::trunk(Canvas& c, float x, float y, float height, float width) const {
    line(c, x, y, x, y - height, width + 1.5f, 0x2c2114, 0.95f);
    line(c, x - 0.3f, y - 0.3f, x - 0.3f, y - height, width, 0x7a5c3a, 1);
}

void Piece::foliage(Canvas& c, float x, float y, float rx, float ry, std::uint32_t leaf, std::uint32_t h, float ragged,
                    float egg) const {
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

std::uint32_t Piece::leafOf(const Mark& k, std::uint32_t dark, std::uint32_t light, std::uint32_t rare) const {
    const float patch = fbm(m_.seed + 38, k.x / 80, k.y / 80) + (rollOf(k.h, 4) - 0.5f) * 0.5f;
    Rgb tone = mix(rgb(dark), rgb(light), ramp(0.2f, 0.85f, patch));
    if (rollOf(k.h, 5) < 0.05f) tone = mix(tone, rgb(rare), 0.35f);
    return packed(lit(tone, 0.92f + 0.16f * rollOf(k.h, 6)));
}

void Piece::bush(Canvas& c, float x, float y, float w, std::uint32_t leaf, std::uint32_t h) const {
    if (m_.above) return crown(c, x, y, w, leaf, h);
    footShadow(c, x, y, w);
    foliage(c, x, y - w * 0.55f, w, w * 0.68f, leaf, h, 0.35f);
}

void Piece::leafyTree(Canvas& c, const Mark& k) const {
    const float a = rollOf(k.h, 2), b = rollOf(k.h, 3), x = k.x, y = k.y, s = k.size;
    const std::uint32_t leaf = leafOf(k, 0x4d6a2d, 0x768636, 0xa98f3c);
    if (m_.above) return treetop(c, k, leaf, 0.10f);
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
        foliage(c, x + lean * r0 * 0.85f, top + r0 * 0.15f, r0 * 0.95f, r0 * 0.76f, shade(leaf, 0.93), k.h + 1, 0.32f);
        foliage(c, x - lean * r0 * 0.9f, top + r0 * 0.3f, r0 * 0.85f, r0 * 0.7f, shade(leaf, 0.97), k.h + 2, 0.32f);
        foliage(c, x - lean * r0 * 0.1f, top - r0 * 0.4f, r0 * 1.05f, r0 * 0.88f, shade(leaf, 1.05), k.h + 3, 0.32f);
    } else { // slender
        const float rx = (3.6f + 1.0f * a) * s, ry = (9.0f + 2.8f * b) * s, stem = 2.6f * s;
        footShadow(c, x, y, rx);
        trunk(c, x, y, stem + 2, 1.5f);
        foliage(c, x, y - stem - ry * 0.9f, rx, ry, shade(leaf, 0.93), k.h, 0.2f, 0.6f);
    }
}

void Piece::conifer(Canvas& c, const Mark& k) const {
    const float kind = rollOf(k.h, 1), a = rollOf(k.h, 2), b = rollOf(k.h, 3), x = k.x, y = k.y;
    const std::uint32_t leaf = leafOf(k, 0x3f5b30, 0x5f7239, 0x5b7f74);
    if (m_.above)
        return coniferCrown(c, x, y,
                            (kind > 0.42f && kind < 0.6f ? 4.4f + 1.4f * a : 6.6f + 3.2f * a * b + 1.4f * b) * k.size,
                            leaf, k.h);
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
        return std::pair{std::min({half - std::abs(dx), (py - top) * 0.6f, foot + 1.6f - 1.4f * (1 - out) - py}), tier};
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

void Piece::palm(Canvas& c, const Mark& k, std::uint32_t leaf) const {
    const float a = rollOf(k.h, 2), b = rollOf(k.h, 3), h = (13 + 7 * a) * k.size, r = (7.5f + 2.5f * b) * k.size;
    const float bend = (b - 0.5f) * 6, x = k.x, y = k.y, tx = x + bend, ty = y - h;
    if (m_.above) return palmCrown(c, x, y, r * 1.25f, leaf, k.h);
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

void Piece::jungleTree(Canvas& c, const Mark& k) const {
    const float kind = rollOf(k.h, 1), a = rollOf(k.h, 2), b = rollOf(k.h, 3), x = k.x, y = k.y, s = k.size;
    const std::uint32_t leaf = leafOf(k, 0x35682f, 0x6a8f34, 0xb0a83e);
    if (m_.above && kind >= 0.34f) return treetop(c, k, leaf, 0.46f);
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

void Piece::flatTree(Canvas& c, const Mark& k) const {
    const float a = rollOf(k.h, 2), b = rollOf(k.h, 3), w = (8.5f + 4 * a) * k.size, h = (9 + 4 * b) * k.size;
    const float x = k.x, y = k.y;
    const std::uint32_t leaf = leafOf(k, 0x6b7a33, 0x8f9440, 0xb0913c);
    if (m_.above) return crown(c, x, y, w * 1.15f, leaf, k.h);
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

void Piece::mountain(Canvas& c, const Mark& k) const {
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

void Piece::hill(Canvas& c, const Mark& k) const {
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

bool Piece::isConifer(const Mark& k, float stray) const {
    if (k.ground != Ground::MixedWoods) return k.ground == Ground::PineForest;
    return fbm(m_.seed + 39, k.x / 40, k.y / 40) + stray > 0.5f;
}

void Piece::blades(Canvas& c, float x, float y, int count, float wide, float high, float spread, std::uint32_t color,
                   float a, std::uint32_t h) const {
    if (m_.above) { // from there their tips point to all sides
        const float from = rollOf(h, 172) * 6.2831853f;
        for (int i = 0; i < count; ++i) {
            const float turn =
                from + 6.2831853f * (static_cast<float>(i) + 0.6f * rollOf(h, 60 + i)) / static_cast<float>(count);
            const float len = high * 0.62f * (0.6f + 0.6f * rollOf(h, 100 + i)), in = std::min(wide, high) * 0.15f;
            line(c, x + std::cos(turn) * in, y + std::sin(turn) * in, x + std::cos(turn) * len,
                 y + std::sin(turn) * len, 1.0f, color, a);
        }
        return;
    }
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

} // namespace dnd::paint
