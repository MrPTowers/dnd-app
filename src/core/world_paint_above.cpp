// The terrains' little pictures as seen from straight above, for city maps that are (#263): treetops, and hills and
// mountains by their light and shade.
#include "core/world_paint_piece.h"

namespace dnd::paint {

namespace {
constexpr float kTurn = 6.2831853f;

bool isHeight(Ground g) { return g == Ground::Hills || g == Ground::Rock || g == Ground::SnowyMountains; }

// How a mountain or a hill stands at a place.
struct Slope {
    float high = 0;
    float facing = 0;  // up to 1 toward the light, down to -1 away from it
    float across = 0;  // pixels from its crest
    float along = 0;   // where along its foot, in spurs or strokes
    float strokes = 0; // the same in pixels
    float down = 1;    // 0 on the crest, 1 at the foot
};

// A mountain: a winding crest, and spurs running down from it on both sides with gullies between them.
struct Mountain {
    static constexpr int kParts = 4;
    float x, y, wide, high, spurs, reach;
    std::uint32_t h;
    std::array<float, kParts + 1> cx{}, cy{};

    // `turn`: which way its crest runs.
    Mountain(const Piece::Mark& k, float turn) : x(k.x), y(k.y), h(k.h) {
        const float a = Piece::rollOf(h, 2), b = Piece::rollOf(h, 3);
        const float half = (12 + 13 * a) * k.size;
        wide = (16 + 5 * b) * k.size;
        high = wide * (0.95f + 0.4f * Piece::rollOf(h, 4));
        spurs = 10.5f + 4 * Piece::rollOf(h, 6); // pixels from one to the next
        reach = half + wide + 5;
        for (int i = 0; i <= kParts; ++i) {
            const float t = 2 * static_cast<float>(i) / kParts - 1,
                        off = (Piece::rollOf(h, 10 + i) - 0.5f) * 9 * k.size;
            const auto at = static_cast<std::size_t>(i);
            cx[at] = x + std::cos(turn) * half * t - std::sin(turn) * off;
            cy[at] = y + std::sin(turn) * half * t + std::cos(turn) * off;
        }
    }
    float up(float px, float py, Slope* out = nullptr) const {
        px += (noise(h, px / 8, py / 8) - 0.5f) * 5;
        py += (noise(h + 2, px / 8, py / 8) - 0.5f) * 5;
        float best = 1e9f, along = 0, strokes = 0, whole = 0, side = 1;
        for (std::size_t i = 0; i < kParts; ++i) {
            const float dx = cx[i + 1] - cx[i], dy = cy[i + 1] - cy[i], len = std::sqrt(dx * dx + dy * dy) + 0.001f;
            const float t = std::clamp(((px - cx[i]) * dx + (py - cy[i]) * dy) / (len * len), 0.0f, 1.0f);
            const float ex = px - cx[i] - dx * t, ey = py - cy[i] - dy * t, d = std::sqrt(ex * ex + ey * ey);
            if (d < best) {
                best = d;
                side = dx * ey - dy * ex > 0 ? 1.0f : -1.0f;
                along = strokes = whole + len * t;
                if (t <= 0 || t >= 1)
                    strokes += std::atan2(ex * dx + ey * dy, std::abs(dx * ey - dy * ex)) * wide * 0.8f;
                // Around its ends the spurs fan out.
                if ((t <= 0 && i == 0) || (t >= 1 && i == kParts - 1)) {
                    const float turned = std::atan2(ex * dx + ey * dy, std::abs(dx * ey - dy * ex));
                    along += turned * wide * 0.62f;
                }
            }
            whole += len;
        }
        // From one spur to the next, uneven, and not across from each other.
        float v = along / spurs + (side > 0 ? 0.0f : 0.45f) + (noise(h + 7, along / 11, side * 3) - 0.5f) * 0.8f;
        v = std::abs(v - std::floor(v) - 0.5f) * 2; // 1 on a spur, 0 in a gully
        const float foot = wide * (0.62f + 0.38f * v) * (0.86f + 0.28f * noise(h + 8, along / 14, side * 5));
        const float down = best / foot;
        if (out) {
            out->across = best * side;
            out->down = down;
            out->along = v;
            out->strokes = strokes + side * best * 0.25f;
        }
        const float tops = 0.74f + 0.40f * noise(h + 9, along / 10, 1); // its crest goes up and down
        return down >= 1 ? 0 : high * tops * (1 - down) * (1 - 0.25f * down);
    }
};

// A hill: a long round back, turned any way.
struct Hill {
    float x, y, rx, ry, cosine, sine;
    std::uint32_t h;
    Hill(const Piece::Mark& k) : x(k.x), y(k.y), h(k.h) {
        const float turn = Piece::rollOf(h, 5) * kTurn;
        rx = (17 + 13 * Piece::rollOf(h, 2)) * k.size, ry = rx * (0.55f + 0.3f * Piece::rollOf(h, 3));
        cosine = std::cos(turn), sine = std::sin(turn);
    }
    float up(float px, float py, Slope* out = nullptr) const {
        const float dx = px - x + (noise(h, px / 15, py / 15) - 0.5f) * 9,
                    dy = py - y + (noise(h + 1, px / 15, py / 15) - 0.5f) * 9;
        const float u = (dx * cosine + dy * sine) / rx, v = (dy * cosine - dx * sine) / ry, d = u * u + v * v;
        if (out) {
            out->down = std::sqrt(d);
            out->along = std::atan2(v, u) * (rx + ry) / 2;
        }
        return d >= 1 ? 0 : ry * 0.62f * (1 - d) * (1 - 0.35f * d);
    }
};

} // namespace

bool Piece::heightOf(Ground g) { return isHeight(g); }

std::pair<float, float> Piece::aboveSpacing(Ground ground, bool ink) {
    switch (ground) {
    case Ground::Hills: return {33.0f, 0.85f};
    case Ground::Rock:
    case Ground::SnowyMountains: return {34.0f, 0.92f};
    case Ground::Forest:
    case Ground::MixedWoods:
    case Ground::AutumnForest:
    case Ground::Jungle: return ink ? std::pair{20.0f, 1.0f} : std::pair{14.5f, 1.0f};
    case Ground::PineForest:
    case Ground::SnowyForest: return ink ? std::pair{17.0f, 1.0f} : std::pair{13.0f, 1.0f};
    default: return spacing(ground, ink);
    }
}

// The hills and mountains run into each other: at each place the highest one shows.
void Piece::heights(Canvas& c, const std::vector<Mark>& marks) const {
    const bool ink = m_.look == PaintLook::Ink;
    std::vector<float> high(static_cast<std::size_t>(r_.w) * static_cast<std::size_t>(r_.h), 0.0f);
    std::vector<int> whose(high.size(), -1);
    std::vector<Mountain> peaks;
    std::vector<Hill> hills;
    std::vector<const Mark*> of;
    const auto raise = [&](const auto& one, float reach, int id) {
        const int x0 = std::max(r_.x, floorOf(one.x - reach)), x1 = std::min(r_.x + r_.w, floorOf(one.x + reach) + 1);
        const int y0 = std::max(r_.y, floorOf(one.y - reach)), y1 = std::min(r_.y + r_.h, floorOf(one.y + reach) + 1);
        for (int py = y0; py < y1; ++py)
            for (int px = x0; px < x1; ++px) {
                const std::size_t i = static_cast<std::size_t>(py - r_.y) * static_cast<std::size_t>(r_.w) +
                                      static_cast<std::size_t>(px - r_.x);
                const float up = one.up(static_cast<float>(px) + 0.5f, static_cast<float>(py) + 0.5f);
                if (up <= high[i]) continue;
                high[i] = up;
                whose[i] = id;
            }
    };
    // Mountains over hills: they are counted from their own end.
    for (const Mark& k : marks)
        if (k.ground == Ground::Hills) hills.emplace_back(k);
    for (const Mark& k : marks)
        if (k.ground != Ground::Hills && isHeight(k.ground)) {
            // Neighbours run much the same way, so they make ranges.
            const float way = (noise(m_.seed + 401, k.x / 170, k.y / 170) * 1.6f + (rollOf(k.h, 5) - 0.5f) * 0.45f);
            peaks.emplace_back(k, way * kTurn / 2);
            of.push_back(&k);
        }
    for (std::size_t i = 0; i < hills.size(); ++i) raise(hills[i], hills[i].rx + 6, static_cast<int>(i));
    const int first = static_cast<int>(hills.size());
    for (std::size_t i = 0; i < peaks.size(); ++i) raise(peaks[i], peaks[i].reach, first + static_cast<int>(i));

    // The light on one of them, by its own slope, as if no other were there.
    const auto lookAt = [](const auto& one, float x, float y) {
        Slope s;
        s.high = one.up(x, y, &s);
        const float gx = one.up(x + 0.8f, y) - one.up(x - 0.8f, y), gy = one.up(x, y + 0.8f) - one.up(x, y - 0.8f);
        s.facing = (gx * 0.62f + gy * 0.70f) / std::sqrt(gx * gx + gy * gy + 0.6f);
        return s;
    };
    const auto lines = [](float v) { return ramp(0.24f, 0.08f, std::abs(v - std::floor(v) - 0.5f)); };
    for (int py = 0; py < r_.h; ++py)
        for (int px = 0; px < r_.w; ++px) {
            const std::size_t i =
                static_cast<std::size_t>(py) * static_cast<std::size_t>(r_.w) + static_cast<std::size_t>(px);
            if (whose[i] < 0) continue;
            const float x = static_cast<float>(r_.x + px) + 0.5f, y = static_cast<float>(r_.y + py) + 0.5f;
            const float dry = ramp(1, 5, -paths_.waterAt(x, y).in) * ramp(1, 6, coastAt(x, y)); // not over a river
            if (whose[i] < first) {
                const Slope s = lookAt(hills[static_cast<std::size_t>(whose[i])], x, y);
                const std::uint32_t id = hills[static_cast<std::size_t>(whose[i])].h;
                // Strokes down the shaded side, longer and shorter.
                const float from = 0.50f + 0.22f * noise(id + 4, s.along / 5, 2);
                const float stroke =
                    lines(s.along / 5.0f) * ramp(from, from + 0.08f, s.down) * ramp(1.0f, 0.93f, s.down);
                if (ink) {
                    const float shaded = ramp(0.02f, -0.22f, s.facing);
                    const float foot = ramp(0.93f, 0.97f, s.down) * ramp(0.25f, -0.1f, s.facing);
                    c.blend(px, py, kInk, std::max(0.75f * stroke * shaded, 0.85f * foot) * dry);
                    continue;
                }
                const float soft = ramp(1.0f, 0.86f, s.down);
                if (s.facing > 0)
                    c.blend(px, py, 0xe9e59c, std::min(0.40f, s.facing * 0.55f) * soft * dry);
                else
                    c.blend(px, py, 0x26321a, std::min(0.55f, -s.facing * 0.72f) * soft * dry);
                c.blend(px, py, 0x39431f, 0.42f * stroke * ramp(-0.05f, -0.35f, s.facing) * dry);
                continue;
            }
            const auto at = static_cast<std::size_t>(whose[i] - first);
            const Mountain& one = peaks[at];
            const Slope s = lookAt(one, x, y);
            const bool snowy = of[at]->ground == Ground::SnowyMountains;
            const float inside = (1 - s.down) * one.wide * 0.8f; // about how far from its foot
            const float cover = std::clamp(inside, 0.0f, 1.0f) * dry;
            const float crest = std::clamp(1.3f - std::abs(s.across), 0.0f, 1.0f);
            if (ink) {
                c.blend(px, py, snowy ? 0xe9e6d8 : 0xd8c9a4, 0.9f * cover);
                const float shaded = ramp(-0.12f, -0.36f, s.facing);
                const float strokes = 0.72f * shaded * lines(s.strokes / 3.4f) *
                                      ramp(0.97f, 0.80f, s.down + 0.3f * noise(one.h + 3, s.strokes / 3.4f, 1));
                const float foot = 0.8f * ramp(1.5f, 0.5f, inside) * ramp(0.35f, -0.05f, s.facing);
                c.blend(px, py, kInk, std::max({0.95f * crest, strokes, foot}) * cover);
                continue;
            }
            const float grain =
                (noise(one.h + 9, x / 1.8f, y / 1.8f) - 0.5f) * 0.13f + (noise(one.h + 6, x / 5, y / 5) - 0.5f) * 0.10f;
            const float warm = rollOf(one.h, 8);
            Rgb color = mix(mix(rgb(0x8f7c5c), rgb(0x857d6c), warm), mix(rgb(0xa8a294), rgb(0xb0a68c), warm),
                            ramp(-0.2f, 0.1f, s.facing));
            float light = 0.98f + 0.44f * s.facing + grain + 0.10f * (0.5f - s.down);
            if (snowy) { // snow from the crest down, farther in the gullies
                const float lies = ramp(-0.05f, 0.05f,
                                        0.66f - s.down - 0.20f * (s.along - 0.5f) + 0.10f * s.facing +
                                            (noise(one.h + 11, x / 4, y / 4) - 0.5f) * 0.35f);
                color = mix(color, rgb(0x8d9098), 0.65f);
                color = mix(color, mix(rgb(0xa6bad4), rgb(0xf5f8fb), ramp(-0.25f, 0.05f, s.facing)), lies);
                light += (1.0f + 0.12f * s.facing + grain * 0.35f - light) * lies * 0.9f;
            }
            light -= 0.36f * crest;
            light = kEdgeLight + (light - kEdgeLight) * ramp(0.4f, 1.9f, inside);
            c.blend(px, py, packed(lit(color, std::clamp(light, 0.3f, 1.35f))), cover);
        }
}

void Piece::crownShadow(Canvas& c, float x, float y, float r) const {
    oval(c, x + r * 0.42f, y + r * 0.48f, r * 1.12f, r * 1.12f, 0x141c0c, 0.62f, true);
}

void Piece::crown(Canvas& c, float x, float y, float r, std::uint32_t leaf, std::uint32_t h) const {
    crownShadow(c, x, y, r);
    if (r < 6.5f) {
        foliage(c, x, y, r, r, leaf, h, 0.38f);
        return;
    }
    // Boughs around the middle, those toward the light the lighter ones, and one over them.
    const int n = 4 + static_cast<int>(rollOf(h, 71) * 2.99f);
    const float from = rollOf(h, 72) * kTurn;
    foliage(c, x, y, r * 0.86f, r * 0.86f, shade(leaf, 0.86), h, 0.3f);
    for (int i = 0; i < n; ++i) {
        const float turn = from + kTurn * (static_cast<float>(i) + 0.5f * rollOf(h, 73 + i)) / static_cast<float>(n);
        const float out = r * 0.55f, size = r * (0.42f + 0.14f * rollOf(h, 80 + i));
        const float side = std::cos(turn) * 0.62f + std::sin(turn) * 0.7f;
        foliage(c, x + std::cos(turn) * out, y + std::sin(turn) * out, size, size, shade(leaf, 1.0 - 0.13 * side),
                h + 11 + static_cast<std::uint32_t>(i), 0.3f);
    }
    foliage(c, x - r * 0.1f, y - r * 0.12f, r * 0.52f, r * 0.52f, shade(leaf, 1.07), h + 31, 0.3f);
}

// A conifer: boughs all around in tiers, the smaller ones nearer the top over the wider.
void Piece::coniferCrown(Canvas& c, float x, float y, float r, std::uint32_t leaf, std::uint32_t h, float snow) const {
    crownShadow(c, x, y, r);
    const int tiers = r > 7.5f ? 4 : 3;
    for (int t = 0; t < tiers; ++t) {
        const float size = r * (1 - 0.80f * static_cast<float>(t) / static_cast<float>(tiers));
        const float points = 9.0f - static_cast<float>(t), from = rollOf(h, 40 + t);
        const std::uint32_t id = h + static_cast<std::uint32_t>(t);
        const int ax = std::max(r_.x, floorOf(x - size - 1)), bx = std::min(r_.x + r_.w, floorOf(x + size + 1) + 1);
        const int ay = std::max(r_.y, floorOf(y - size - 1)), by = std::min(r_.y + r_.h, floorOf(y + size + 1) + 1);
        for (int py = ay; py < by; ++py)
            for (int px = ax; px < bx; ++px) {
                const float dx = static_cast<float>(px) + 0.5f - x, dy = static_cast<float>(py) + 0.5f - y;
                const float d = std::sqrt(dx * dx + dy * dy), turn = (std::atan2(dy, dx) / kTurn + from + 1) * points;
                const float bough = std::abs(turn - std::floor(turn) - 0.5f) * 2; // 0 in the middle of one, 1 between
                const float uneven = rollOf(id, 50 + static_cast<int>(std::floor(turn)) % static_cast<int>(points));
                const float edge = size * (0.80f + 0.20f * uneven) * (1 - 0.34f * bough * std::sqrt(bough));
                const float inside = edge - d, cover = std::clamp(inside + 0.5f, 0.0f, 1.0f);
                if (cover <= 0) continue;
                const float side = (dx * 0.62f + dy * 0.70f) / r;
                float light = 1.02f - 0.42f * side + 0.05f * static_cast<float>(t) - 0.22f * ramp(0.45f, 1, bough) +
                              (noise(id, dx / 1.3f + 20, dy / 1.3f + 20) - 0.5f) * 0.25f;
                light = kEdgeLight + (light - kEdgeLight) * ramp(0.2f, 1.4f, inside);
                Rgb color = lit(rgb(leaf), light);
                if (snow > 0) {
                    const float lies = snow * ramp(0.75f, 0.35f, bough) * ramp(0.9f, 2.0f, inside);
                    color = mix(color, side > 0.1f ? rgb(0xc3d2e4) : rgb(0xf6f9fc), lies);
                }
                c.blend(px - r_.x, py - r_.y, packed(color), cover);
            }
    }
}

// A palm: fronds all around, each bent a little, split along its edges.
void Piece::palmCrown(Canvas& c, float x, float y, float r, std::uint32_t leaf, std::uint32_t h) const {
    crownShadow(c, x, y, r * 0.8f);
    const int n = 8 + static_cast<int>(rollOf(h, 60) * 2.99f);
    const float from = rollOf(h, 61) * kTurn, bend = rollOf(h, 62) < 0.5f ? -0.35f : 0.35f;
    for (int pass = 0; pass < 2; ++pass)
        for (int i = 0; i < n; ++i) {
            const float turn =
                from + kTurn * (static_cast<float>(i) + 0.4f * rollOf(h, 20 + i)) / static_cast<float>(n);
            const float len = r * (0.82f + 0.25f * rollOf(h, 40 + i));
            const float mx = x + std::cos(turn) * len * 0.55f, my = y + std::sin(turn) * len * 0.55f;
            const float ex = x + std::cos(turn + bend) * len, ey = y + std::sin(turn + bend) * len;
            const double side = std::cos(turn) * 0.62 + std::sin(turn) * 0.7;
            const std::uint32_t color = pass == 0 ? shade(leaf, 0.36) : shade(leaf, 1.06 - 0.26 * side);
            line(c, x, y, mx, my, pass == 0 ? 4.0f : 2.4f, color, 1);
            line(c, mx, my, ex, ey, pass == 0 ? 3.2f : 1.6f, color, 1);
            if (pass == 1) line(c, x, y, mx, my, 0.8f, shade(leaf, 0.62), 0.7f); // its rib
        }
    oval(c, x, y, 1.5f, 1.5f, 0x5c4a2a, 1);
}

// A leafless tree: boughs going out from its stem and forking, and their thin shadow beside it.
void Piece::bareCrown(Canvas& c, float x, float y, float r, std::uint32_t wood, std::uint32_t shadow,
                      std::uint32_t h) const {
    const int n = 5 + static_cast<int>(rollOf(h, 60) * 1.99f);
    const float from = rollOf(h, 61) * kTurn;
    for (int pass = 0; pass < 3; ++pass) { // the shadow, the dark edge, the wood
        const float off = pass == 0 ? r * 0.32f : pass == 2 ? -0.3f : 0.0f, more = pass == 1 ? 1.4f : 0.0f;
        const std::uint32_t color = pass == 0 ? shadow : pass == 1 ? shade(wood, 0.42) : wood;
        const float a = pass == 0 ? 0.35f : 1.0f;
        const auto bough = [&](float x0, float y0, float x1, float y1, float wide) {
            line(c, x + x0 + off, y + y0 + off, x + x1 + off, y + y1 + off, wide + more, color, a);
        };
        for (int i = 0; i < n; ++i) {
            const float turn =
                from + kTurn * (static_cast<float>(i) + 0.6f * rollOf(h, 20 + i)) / static_cast<float>(n);
            const float len = r * (0.72f + 0.35f * rollOf(h, 30 + i)), bend = (rollOf(h, 40 + i) - 0.5f) * 0.9f;
            const float mx = std::cos(turn) * len * 0.5f, my = std::sin(turn) * len * 0.5f;
            bough(0, 0, mx, my, 1.9f);
            bough(mx, my, std::cos(turn + bend * 0.5f) * len, std::sin(turn + bend * 0.5f) * len, 1.1f);
            for (const float way : {-0.62f, 0.55f})
                bough(mx, my, mx + std::cos(turn + way) * len * 0.36f, my + std::sin(turn + way) * len * 0.36f, 0.8f);
        }
    }
    oval(c, x, y, 1.9f, 1.9f, shade(wood, 1.15), 1);
}

// The woods' trees. `bare`: how likely a bush is instead.
void Piece::treetop(Canvas& c, const Mark& k, std::uint32_t leaf, float bushes) const {
    const float a = rollOf(k.h, 2), b = rollOf(k.h, 3), kind = rollOf(k.h, 1) - (k.size < 0.9f ? 0.2f : 0.0f);
    if (kind < bushes) {
        crown(c, k.x, k.y, (3.4f + 2.2f * a) * k.size, shade(leaf, 0.94), k.h);
        if (b > 0.5f) crown(c, k.x + 5.5f * k.size, k.y + 2, (2.8f + 1.4f * b) * k.size, leaf, k.h + 5);
        return;
    }
    crown(c, k.x, k.y, (7.4f + 5.6f * a * b + 1.6f * b) * k.size, leaf, k.h);
}

// On parchment: a ring of scallops, shaded on its lower right.
void Piece::inkCrown(Canvas& c, float x, float y, float r, std::uint32_t paper, std::uint32_t h) const {
    oval(c, x, y, r * 0.98f, r * 0.98f, paper, 1);
    const int n = 7 + static_cast<int>(rollOf(h, 71) * 2.99f);
    const float from = rollOf(h, 72) * kTurn;
    for (int i = 0; i < n; ++i) {
        const float a = from + kTurn * static_cast<float>(i) / static_cast<float>(n);
        const float bx = x + std::cos(a) * r * 0.74f, by = y + std::sin(a) * r * 0.74f, br = r * 0.40f;
        for (int s = 0; s < 6; ++s) {
            const float q = a - 1.2f + 2.4f * static_cast<float>(s) / 6, e = q + 0.4f;
            line(c, bx + std::cos(q) * br, by + std::sin(q) * br, bx + std::cos(e) * br, by + std::sin(e) * br, 1.25f,
                 kInk, 0.9f);
        }
    }
    for (int i = 0; i < 4; ++i) { // leaves in the shade
        const float a = 0.05f + 0.42f * static_cast<float>(i), out = r * (0.55f + 0.15f * static_cast<float>(i % 2));
        const float lx = x + std::cos(a) * out, ly = y + std::sin(a) * out;
        line(c, lx + 1.3f, ly - 1.3f, lx - 1.3f, ly + 1.3f, 1.1f, kInk, 0.6f);
    }
}

// And a conifer: its boughs as strokes from the top, in a ragged ring.
void Piece::inkConifer(Canvas& c, float x, float y, float r, std::uint32_t paper, std::uint32_t h) const {
    oval(c, x, y, r * 0.95f, r * 0.95f, paper, 1);
    constexpr int kBoughs = 9;
    const float from = rollOf(h, 72) * kTurn;
    for (int i = 0; i < kBoughs; ++i) {
        const float a = from + kTurn * static_cast<float>(i) / kBoughs, half = kTurn / kBoughs / 2;
        const float ex = x + std::cos(a) * r, ey = y + std::sin(a) * r;
        for (const float s : {-half, half})
            line(c, ex, ey, x + std::cos(a + s) * r * 0.62f, y + std::sin(a + s) * r * 0.62f, 1.2f, kInk, 0.9f);
        const bool dark = std::cos(a) * 0.62f + std::sin(a) * 0.7f > 0.1f;
        line(c, x + std::cos(a) * r * 0.2f, y + std::sin(a) * r * 0.2f, x + std::cos(a) * r * (dark ? 0.8f : 0.45f),
             y + std::sin(a) * r * (dark ? 0.8f : 0.45f), 1, kInk, dark ? 0.75f : 0.45f);
    }
}

bool Piece::aboveInk(Canvas& c, const Mark& k) const {
    const float a = rollOf(k.h, 2), b = rollOf(k.h, 3), s = k.size;
    switch (k.ground) {
    case Ground::Forest:
    case Ground::PineForest:
    case Ground::MixedWoods:
        if (isConifer(k, (b - 0.5f) * 0.35f))
            inkConifer(c, k.x, k.y, (6.6f + 2.4f * a) * s, 0xccc896, k.h);
        else
            inkCrown(c, k.x, k.y, (7 + 4 * a) * s, 0xd2cc9b, k.h);
        return true;
    case Ground::Grass: inkTuft(c, k.x, k.y, 4.2f + 1.4f * a, k.h); return true;
    case Ground::Swamp:
        inkTuft(c, k.x, k.y, 5 + 1.6f * a, k.h);
        line(c, k.x - 9, k.y + 7, k.x + 8, k.y + 7, 1.2f, kInk, 0.7f);
        line(c, k.x - 3 + a * 6, k.y + 10, k.x + 6 + a * 6, k.y + 10, 1.2f, kInk, 0.5f);
        return true;
    case Ground::Savanna:
        if (b < 0.55f)
            inkCrown(c, k.x, k.y, (6.5f + 3 * a) * s, 0xe0cf96, k.h);
        else
            inkTuft(c, k.x, k.y, 4.2f, k.h, 0.7f);
        return true;
    case Ground::Jungle:
        if (b < 0.4f)
            inkPalm(c, k.x, k.y, (7.5f + 2.5f * a) * s, 0xc3cc97, k.h);
        else
            inkCrown(c, k.x, k.y, (6.5f + 3.5f * a) * s, 0xc3cc97, k.h);
        return true;
    case Ground::Volcanic: inkVolcano(c, k.x, k.y, (12 + 5 * a) * s, 3.4f, 0xc4b19b, k.h); return true;
    case Ground::Desert:
        if (b >= 0.10f) return false;
        inkDune(c, k.x, k.y, 9 + 5 * a, k.h);
        return true;
    case Ground::Badlands: inkStone(c, k.x, k.y, (10 + 6 * a) * s, 0.62f, 0xdfb68c, k.h); return true;
    case Ground::FlowerMeadow:
        if (a < 0.34f) {
            inkTuft(c, k.x, k.y, 4.5f, k.h);
            return true;
        }
        for (int i = 0; i < 1 + static_cast<int>(b * 2.99f); ++i) { // petals around an open middle
            const float x = k.x + 15 * (rollOf(k.h, 20 + i) - 0.5f) * (i > 0),
                        y = k.y + 15 * (rollOf(k.h, 30 + i) - 0.5f) * (i > 0);
            for (const bool dark : {true, false})
                for (int n = 0; n < 5; ++n) {
                    const float turn = kTurn * (static_cast<float>(n) + a) / 5;
                    oval(c, x + 2.2f * std::cos(turn), y + 2.2f * std::sin(turn), dark ? 2.5f : 1.5f,
                         dark ? 2.5f : 1.5f, dark ? kInk : 0xe9dfb8, dark ? 0.85f : 1.0f);
                }
            oval(c, x, y, 0.9f, 0.9f, kInk, 1);
        }
        return true;
    case Ground::Beach: {
        const float u = rollOf(k.h, 1) < 0.5f && aloneIn(k) ? 0.2f : rollOf(k.h, 1);
        if (u < 0.10f) {
            inkPalm(c, k.x, k.y, (9 + 2 * a) * s, 0xe6d8b0, k.h);
        } else if (u < 0.24f) {
            inkDune(c, k.x, k.y, 10 + 5 * a, k.h);
            inkTuft(c, k.x - 6, k.y - 5, 4, k.h, 0.75f);
        } else {
            return false;
        }
        return true;
    }
    case Ground::Mangrove:
        for (int i = 0; i < 8; ++i) { // roots from under the crown
            const float turn = kTurn * (static_cast<float>(i) + 0.6f * rollOf(k.h, 60 + i)) / 8, r = (7 + 3 * a) * s;
            line(c, k.x, k.y, k.x + std::cos(turn) * r * 1.4f, k.y + std::sin(turn) * r * 1.4f, 1.1f, kInk, 0.75f);
        }
        inkCrown(c, k.x, k.y, (7 + 3 * a) * s, 0xc3c596, k.h);
        return true;
    case Ground::Steppe:
        if (rollOf(k.h, 1) < 0.45f && !aloneIn(k)) {
            inkTuft(c, k.x, k.y, 4.4f + a, k.h, 0.75f);
        } else {
            inkStone(c, k.x + 5 * s, k.y - 3 * s, 3.2f * s, 0.5f, 0xdfcfa2, k.h + 1);
            inkStone(c, k.x, k.y, (4.5f + 2.5f * a) * s, 0.5f, 0xdfcfa2, k.h);
        }
        return true;
    case Ground::EnchantedForest: {
        const float r = (7 + 3 * a) * s, kind = rollOf(k.h, 1);
        if (kind < 0.10f) {
            for (int i = 0; i < 3; ++i) { // little mushrooms
                const float x = k.x + 10 * (rollOf(k.h, 20 + i) - 0.5f), y = k.y + 10 * (rollOf(k.h, 30 + i) - 0.5f);
                oval(c, x, y, 2.7f, 2.7f, kInk, 0.9f);
                oval(c, x, y, 1.6f, 1.6f, 0xc6cfae, 1);
            }
            return true;
        }
        inkCrown(c, k.x, k.y, r, 0xc6cfae, k.h);
        if (kind > 0.55f) { // a second crown over the first
            inkCrown(c, k.x - r * 0.1f, k.y - r * 0.1f, r * 0.52f, 0xc6cfae, k.h + 1);
            return true;
        }
        float ox = 0, oy = 0;
        for (int i = 0; i <= 14; ++i) { // a curl inside it
            const float t = static_cast<float>(i) / 14, turn = kTurn * (b + 1.1f * t), far = r * (0.62f - 0.5f * t);
            const float x = k.x + std::cos(turn) * far, y = k.y + std::sin(turn) * far;
            if (i) line(c, ox, oy, x, y, 1.1f, kInk, 0.65f);
            ox = x, oy = y;
        }
        return true;
    }
    case Ground::DeadForest: {
        if (rollOf(k.h, 1) >= 0.09f || s <= 0.85f) {
            inkBare(c, k.x, k.y, (8 + 5 * a) * s, k.h);
            return true;
        }
        const auto box = [&](float half, float y0, float y1) { // a stone, and the grave before it
            shape(c, k.x - half, k.y + y0, k.x + half, k.y + y1, 0xd9cdb0, [](float, float) { return 1.0f; });
            line(c, k.x - half, k.y + y0, k.x + half, k.y + y0, 1.2f, kInk, 0.9f);
            line(c, k.x + half, k.y + y0, k.x + half, k.y + y1, 1.2f, kInk, 0.9f);
            line(c, k.x + half, k.y + y1, k.x - half, k.y + y1, 1.2f, kInk, 0.9f);
            line(c, k.x - half, k.y + y1, k.x - half, k.y + y0, 1.2f, kInk, 0.9f);
        };
        box(3.2f, -2, 9);
        box(4.2f, -5, -2);
        return true;
    }
    case Ground::GiantMushrooms: {
        const float r = (6 + 3.4f * a) * s;
        const auto cap = [&](float x, float y, float size) {
            oval(c, x, y, size + 1.2f, size + 1.2f, kInk, 0.9f);
            oval(c, x, y, size, size, 0xddcba2, 1);
            for (int i = 0; i < 4; ++i) { // shade at its edge
                const float turn = 0.1f + 0.42f * static_cast<float>(i);
                line(c, x + std::cos(turn) * size * 0.92f, y + std::sin(turn) * size * 0.92f,
                     x + std::cos(turn) * size * 0.62f, y + std::sin(turn) * size * 0.62f, 1.0f, kInk, 0.55f);
            }
        };
        if (b < 0.5f) cap(k.x + r * 0.95f, k.y + r * 0.6f, 2.7f * s);
        cap(k.x, k.y, r);
        for (int i = 0; i < 5; ++i) { // spots
            const float turn = kTurn * (static_cast<float>(i) + b) / 4, far = i < 4 ? r * 0.52f : 0.0f;
            oval(c, k.x + std::cos(turn) * far, k.y + std::sin(turn) * far, r * 0.17f + 0.6f, r * 0.17f + 0.6f, kInk,
                 0.6f);
            oval(c, k.x + std::cos(turn) * far, k.y + std::sin(turn) * far, r * 0.17f - 0.3f, r * 0.17f - 0.3f,
                 0xe9dcb8, 1);
        }
        return true;
    }
    case Ground::SnowyForest: inkConifer(c, k.x, k.y, (6.6f + 2.4f * a) * s, 0xe6e4d6, k.h); return true;
    case Ground::AutumnForest: inkCrown(c, k.x, k.y, (7 + 4 * a) * s, 0xdfc28d, k.h); return true;
    default: return false;
    }
}

} // namespace dnd::paint
