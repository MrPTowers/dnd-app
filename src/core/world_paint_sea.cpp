// The sea: shallow, deep and overgrown, in both looks.
#include "core/world_paint_art.h"

namespace dnd::paint {

namespace {

using Mark = Piece::Mark;

// ---- For all of them

// Noise turned a little, so that nothing follows the picture's sides.
float turned(std::uint32_t seed, float x, float y, float wide, float high) {
    return noise(seed, (x * 0.89f + y * 0.45f) / wide, (y * 0.89f - x * 0.45f) / high);
}

// A point of a drawn stroke, with how wide and how strong it is there.
struct Tip {
    float x, y, wide, a;
};

// A bent stroke through points, drawn once, so that where its parts meet it isn't darker.
template <std::size_t N>
void stroke(const Piece& p, Canvas& c, const std::array<Tip, N>& at, std::uint32_t color) {
    float x0 = at[0].x, x1 = x0, y0 = at[0].y, y1 = y0;
    for (const Tip& t : at) {
        x0 = std::min(x0, t.x - t.wide);
        x1 = std::max(x1, t.x + t.wide);
        y0 = std::min(y0, t.y - t.wide);
        y1 = std::max(y1, t.y + t.wide);
    }
    p.shape(c, x0 - 1, y0 - 1, x1 + 1, y1 + 1, color, [&](float x, float y) {
        float most = 0;
        for (std::size_t i = 0; i + 1 < N; ++i) {
            const Tip &a = at[i], &b = at[i + 1];
            const float dx = b.x - a.x, dy = b.y - a.y;
            const float t =
                std::clamp(((x - a.x) * dx + (y - a.y) * dy) / std::max(0.001f, dx * dx + dy * dy), 0.0f, 1.0f);
            const float ex = x - a.x - dx * t, ey = y - a.y - dy * t, wide = a.wide + (b.wide - a.wide) * t;
            const float in = wide / 2 + 0.5f - std::sqrt(ex * ex + ey * ey);
            most = std::max(most, std::clamp(in, 0.0f, 1.0f) * (a.a + (b.a - a.a) * t));
        }
        return most;
    });
}

// How far from land a place in the sea is, in pixels, up to about 90.
float offshore(const Piece& p, float x, float y) { return -p.coastAt(x, y); }

// The middle of a small patch, which gets the one picture that tells what it is.
bool alone(const Piece& p, const Mark& k) {
    if (p.amountAt(k.ground, k.x, k.y) < 0.6f) return false;
    for (const auto& [dx, dy] : {std::pair{40.0f, 0.0f}, {-40.0f, 0.0f}, {0.0f, 40.0f}, {0.0f, -40.0f}})
        if (p.amountAt(k.ground, k.x + dx, k.y + dy) > 0.5f) return false;
    return true;
}

// Light on the bottom of clear water: soft winding streaks that meet and part. It lies over everything down there, so
// the ground and what stands on it both use it.
float netAt(std::uint32_t seed, float x, float y) {
    const float sway = noise(seed + 301, x / 21, y / 17) * 22;
    const float one = std::abs(noise(seed + 302, (x + sway) / 21, (y - sway * 0.6f) / 9) - 0.5f);
    const float two = std::abs(noise(seed + 303, (x - sway) / 16, (y + sway * 0.7f) / 12) - 0.5f);
    return std::max(ramp(0.09f, 0, one), 0.8f * ramp(0.08f, 0, two));
}

// A slope drawn in steps, each with a clear edge: 0 at `v` = 0, 1 from the last step on.
float steps(float v, float first, float second, float third, float edge) {
    return 0.24f * ramp(first, first + edge, v) + 0.36f * ramp(second, second + edge, v) +
           0.40f * ramp(third, third + edge, v);
}

// ---- Shallows

// A long bank of sand, bent like a sickle. How far inside a place is: 0 at its edge, 1 in the middle.
struct Bank {
    float x, y, along, across, turn, bend;
    std::uint32_t h;
    float inside(float px, float py) const {
        const float dx = px - x, dy = py - y, cs = std::cos(turn), sn = std::sin(turn);
        const float u = (dx * cs + dy * sn) / along;
        const float v = (dy * cs - dx * sn) / across - bend * (u * u - 0.3f);
        const float uneven = (turned(h, px, py, 17, 13) - 0.5f) * 0.6f + (turned(h + 1, px, py, 7, 6) - 0.5f) * 0.2f;
        return 1 - std::sqrt(u * u + v * v) + uneven * ramp(1.45f, 0.9f, std::max(std::abs(u), std::abs(v)));
    }
    float reach() const { return std::min(46.0f, std::max(along, across) * 1.3f); }
};
Bank bankAt(const Piece& p, const Mark& k, float least, float most) {
    const float a = Piece::rollOf(k.h, 1), b = Piece::rollOf(k.h, 2);
    const float room = std::max(9.0f, offshore(p, k.x, k.y) - 7);
    const float along = std::min(room, (least + (most - least) * a * a) * k.size);
    // Currents lay the banks of one stretch of sea much the same way.
    const float turn = (noise(p.m_.seed + 300, k.x / 170, k.y / 170) - 0.5f) * 2.4f + (b - 0.5f) * 0.7f;
    const float bend = (Piece::rollOf(k.h, 3) - 0.5f) * 1.3f;
    return {k.x, k.y, along, along * (0.34f + 0.24f * Piece::rollOf(k.h, 4)), turn, bend, k.h};
}

// How high the sand lies: under 0 deeper water, 0..1 a bank under water, over 1 dry.
float sandAt(std::uint32_t seed, float x, float y, float amount) {
    const float sway = noise(seed + 304, x / 60, y / 60) * 46;
    const float n = turned(seed + 305, x + sway, y - sway, 78, 38) * 0.76f + turned(seed + 306, x, y, 24, 15) * 0.24f;
    return (n - 0.52f - 0.45f * ramp(0.95f, 0.4f, amount)) / 0.2f; // smaller toward a border
}

// A bank's colors by its height: pale water in two steps, wet sand and dry.
Rgb bankColor(Rgb water, float high, float grain) {
    water = mix(water, rgb(0x7fc4ba), 0.75f * ramp(-0.22f, -0.12f, high));
    water = mix(water, rgb(0xa6d3bd), 0.8f * ramp(0.12f, 0.24f, high));
    water = mix(water, rgb(0xcfcda2), 0.8f * ramp(0.48f, 0.62f, high));
    return mix(water, lit(rgb(0xdfcd98), 0.98f + 0.04f * grain), ramp(0.99f, 1.05f, high));
}

Rgb shallowsGround(const Spot& s) {
    // Beside land it reaches the coast, so no dark water is left between it and the coast's own pale one.
    const float there = s.sea + 0.6f * ramp(0.01f, 0.45f, s.sea) * ramp(80, 12, s.shore);
    const float over = 0.35f * ramp(0.0f, 0.75f, there) + 0.65f * steps(there, 0.14f, 0.34f, 0.56f, 0.07f);
    Rgb water = mix(rgb(0x4394a3), rgb(0x5cabaf), ramp(0.25f, 0.75f, s.broad));
    const float high = sandAt(s.seed, s.x, s.y, s.amount);
    water = bankColor(water, high, s.fine + 0.5f);
    if (high > 0.8f && high < 1.25f) { // foam along the dry sand, as wide everywhere
        const float dx = sandAt(s.seed, s.x + 1, s.y, s.amount) - high,
                    dy = sandAt(s.seed, s.x, s.y + 1, s.amount) - high;
        const float slope = std::sqrt(dx * dx + dy * dy);
        water = mix(water, rgb(0xeaf4ea),
                    0.85f * ramp(1.7f, 0.7f, std::abs(high - 1) / (slope + 0.001f)) * ramp(0.026f, 0.040f, slope));
    }
    if (high < 0.95f) water = mix(water, rgb(0xc9ece0), 0.17f * netAt(s.seed, s.x, s.y));
    return mix(s.under, lit(water, 1 + s.fine * 0.03f), over);
}

// A bank of its own in each small patch, where the ground may have none.
void shallowsMark(const Piece& p, Canvas& c, const Mark& k) {
    if (!alone(p, k) || sandAt(p.m_.seed, k.x, k.y, 1) > 0.3f) return;
    const Bank bank = bankAt(p, k, 18, 32);
    const float r = bank.reach();
    const auto each = [&](std::uint32_t color, float strong, float from, float to) {
        p.shape(c, k.x - r, k.y - r, k.x + r, k.y + r, color,
                [&](float x, float y) { return strong * ramp(from, to, bank.inside(x, y)); });
    };
    each(0x7fc4ba, 0.75f, -0.30f, -0.18f);
    each(0xa6d3bd, 0.8f, 0.02f, 0.12f);
    each(0xcfcda2, 0.8f, 0.24f, 0.33f);
    each(0xeaf4ea, 0.85f, 0.50f, 0.55f);
    each(0xe0cf9c, 1.0f, 0.60f, 0.66f);
}

// ---- Deep ocean
Rgb deepOceanGround(const Spot& s) {
    // The bottom falls away in ledges.
    const float over = 0.35f * ramp(0.0f, 0.9f, s.sea) + 0.65f * steps(s.sea, 0.16f, 0.42f, 0.70f, 0.08f);
    return mix(s.under, swellWater(s, 0x15334d, 0x1f4a6e), over);
}

void deepOceanMark(const Piece& p, Canvas& c, const Mark& k) {
    constexpr WaveColors kColors = {0x0f2a40, 0x4a7fa2, 0x9cc3d4};
    if (p.amountAt(k.ground, k.x, k.y) < 0.5f) return;
    const float a = Piece::rollOf(k.h, 1), b = Piece::rollOf(k.h, 2), length = (34 + 40 * a * a) * k.size;
    const float high = (2.8f + 1.6f * a) * k.size;
    if (b < 0.45f)
        swellWave(p, c, kColors, k.x + (b < 0.2f ? -0.3f : 0.3f) * length, k.y - 6.5f, length * 0.55f, high * 0.7f,
                  0.7f, k.h + 5);
    swellWave(p, c, kColors, k.x, k.y, length, high, 1, k.h);
}

// ---- Coral reef

// The reef: over 0 on it, by how far, up to about 1. A few big banks with bays and gaps.
float reefAt(std::uint32_t seed, float x, float y, float amount) {
    const float sway = noise(seed + 322, x / 37, y / 37) * 26;
    const float n = turned(seed + 320, x + sway, y - sway, 58, 44) * 0.72f + turned(seed + 321, y, x, 21, 18) * 0.28f;
    return (n - 0.49f - 0.5f * ramp(0.9f, 0.45f, amount)) / 0.22f;
}

constexpr std::uint32_t kReefWater = 0x3c8f9f;

Rgb coralReefGround(const Spot& s) {
    const float over = 0.35f * ramp(0.0f, 0.75f, s.sea) + 0.65f * steps(s.sea, 0.14f, 0.34f, 0.56f, 0.07f);
    Rgb water = mix(rgb(0x3b8b9c), rgb(0x54a5ac), ramp(0.25f, 0.75f, s.broad));
    // Pale sand around the reef; its own shade falls to the lower right.
    const float reef = reefAt(s.seed, s.x, s.y, s.amount), above = reefAt(s.seed, s.x - 6, s.y - 7, s.amount);
    water = mix(water, rgb(0x8ccabd), 0.6f * ramp(-0.75f, -0.1f, reef));
    water = mix(water, rgb(0x1f5e73), 0.62f * ramp(-0.12f, 0.12f, std::max(reef, above)));
    if (reef < 0.1f) water = mix(water, rgb(0xc9ece0), 0.18f * netAt(s.seed, s.x, s.y));
    return mix(s.under, lit(water, 1 + s.fine * 0.03f), over);
}

// The corals. They stand on (x, y), seen from the side a little above, `r` is about half their width. Their feet take
// more of the water's color than their tops, and the light net falls over all of them.
struct Coral {
    const Piece& p;
    Canvas& c;
    float x, y, r;
    Rgb color;
    float veil;
    std::uint32_t h;

    float roll(int i) const { return Piece::rollOf(h, i); }
    std::uint32_t tone(float up, float light = 1) const { // `up`: 0 at the foot, 1 at the top
        return packed(mix(lit(color, light), rgb(kReefWater), std::min(0.9f, veil + 0.24f * (1 - up))));
    }
    float glow(float px, float py) const { return 0.24f * netAt(p.m_.seed, px, py); }
    void shadow(float wide) const {
        p.oval(c, x + wide * 0.3f, y + 0.5f, wide * 1.2f, wide * 0.45f, 0x174c60, 0.6f * (1 - veil * 0.4f), true);
    }

    // A tapering limb, lit on its left side.
    void limb(const Tip& a, const Tip& b, std::uint32_t shade) const {
        const float w = std::max(a.wide, b.wide);
        p.shaded(c, std::min(a.x, b.x) - w, std::min(a.y, b.y) - w, std::max(a.x, b.x) + w, std::max(a.y, b.y) + w,
                 shade, [&](float px, float py) {
                     const float dx = b.x - a.x, dy = b.y - a.y;
                     const float t =
                         std::clamp(((px - a.x) * dx + (py - a.y) * dy) / (dx * dx + dy * dy + 0.001f), 0.0f, 1.0f);
                     const float ex = px - a.x - dx * t, ey = py - a.y - dy * t;
                     const float half = (a.wide + (b.wide - a.wide) * t) / 2, d = std::sqrt(ex * ex + ey * ey);
                     const float light = 1 - 0.2f * (ex + ey * 0.6f) / std::max(0.7f, half) + glow(px, py);
                     return std::pair{std::clamp(half + 0.45f - d, 0.0f, 1.0f), light};
                 });
    }

    // Antlers: a few stems from one foot, forking twice, with pale tips.
    void staghorn() const {
        if (p.m_.above) { // it branches out to all sides
            shadow(r);
            for (int pass = 0; pass < 2; ++pass)
                for (int i = 0; i < 7; ++i) {
                    const float turn = 0.8976f * (static_cast<float>(i) + 0.6f * roll(30 + i)),
                                far = r * (0.55f + 0.2f * roll(40 + i));
                    const float more = pass ? 0 : 1.3f;
                    const auto tint = [&](float up) {
                        return pass ? tone(up, 0.95f + 0.25f * up) : tone(up * 0.5f, 0.55f);
                    };
                    const Tip mid{x, y, 2.5f + more, 1},
                        knee{x + std::cos(turn) * far, y + std::sin(turn) * far, 2.0f + more, 1};
                    limb(mid, knee, tint(0.5f));
                    for (const float fork : {-0.55f, 0.5f})
                        limb(knee,
                             {knee.x + std::cos(turn + fork) * far * 0.7f, knee.y + std::sin(turn + fork) * far * 0.7f,
                              1.4f + more, 1},
                             tint(1));
                }
            return;
        }
        shadow(r * 0.8f);
        const int stems = 3 + static_cast<int>(1.9f * roll(20));
        for (int pass = 0; pass < 2; ++pass) // first a darker edge below them all
            for (int i = 0; i < stems; ++i) {
                const float t = static_cast<float>(i) / static_cast<float>(stems - 1) - 0.5f, a = roll(30 + i);
                const float turn = t * 1.9f + (a - 0.5f) * 0.4f, len = r * (0.85f + 0.3f * a), more = pass ? 0 : 1.3f;
                const auto end = [&](const Tip& from, float way, float far, float wide) {
                    return Tip{from.x + std::sin(way) * far, from.y - std::cos(way) * far, wide + more, 1};
                };
                const auto tint = [&](float up) {
                    return pass ? tone(up, 0.95f + 0.25f * up) : tone(up * 0.5f, 0.55f);
                };
                const Tip foot{x + t * r * 0.35f, y, 2.7f + more, 1}, knee = end(foot, turn, len * 0.75f, 2.2f);
                limb(foot, knee, tint(0.3f));
                for (const float fork : {-0.5f, 0.42f}) {
                    const Tip elbow = end(knee, turn + fork, len * 0.5f, 1.8f);
                    limb(knee, elbow, tint(0.65f));
                    limb(elbow, end(elbow, turn + fork * 0.2f, len * 0.4f, 1.3f), tint(1));
                    if (a > 0.35f) limb(elbow, end(elbow, turn + fork * 2.1f, len * 0.3f, 1.3f), tint(1));
                }
            }
    }

    // A sea fan: one flat leaf like a net, with ribs spreading from a short stalk.
    void fan() const {
        if (p.m_.above) { // on its edge: a wavy line, with its lit rim
            shadow(r * 0.8f);
            const float turn = 6.2832f * roll(21), cs = std::cos(turn), sn = std::sin(turn);
            for (int leaf = 0; leaf < 3; ++leaf) {
                const float off = (static_cast<float>(leaf) - 1) * r * 0.5f;
                const auto at = [&](float t) {
                    const float side = off + r * 0.14f * std::sin(t * 4 + 3 * roll(50 + leaf));
                    return Tip{x + (t * cs) * r - sn * side, y + (t * sn) * r + cs * side, 1, 1};
                };
                for (int pass = 0; pass < 2; ++pass)
                    for (int i = 0; i < 7; ++i) {
                        Tip a = at(-0.95f + 0.27f * static_cast<float>(i)),
                            b = at(-0.68f + 0.27f * static_cast<float>(i));
                        a.wide = b.wide = pass ? 1.5f : 2.9f;
                        limb(a, b, pass ? tone(1, 1.1f) : tone(0.3f, 0.6f));
                    }
            }
            return;
        }
        shadow(r * 0.6f);
        const float lean = (roll(21) - 0.5f) * 0.7f, high = r * 1.9f, open = 0.85f + 0.25f * roll(22);
        limb({x, y, 2, 1}, {x + lean * 2, y - high * 0.25f, 1.6f, 1}, tone(0.1f, 0.6f));
        const float fx = x + lean, fy = y - high * 0.12f;
        for (int part = 0; part < 2; ++part) // the lower half lies deeper than the upper
            p.shaded(c, fx - high, part ? fy - high : fy - high * 0.5f, fx + high, part ? fy - high * 0.5f : fy,
                     tone(part ? 0.9f : 0.3f), [&](float px, float py) {
                         const float dx = px - fx, dy = fy - py, d = std::sqrt(dx * dx + dy * dy) + 0.001f;
                         const float turn = std::atan2(dx, dy) - lean * 0.6f;
                         const float notch = 0.3f * (noise(h + 6, 9 + turn * 3.2f, 0.5f) - 0.5f);
                         const float edge = high * (0.86f + notch) * (1 - 0.22f * turn * turn);
                         const float in = std::min(edge - d, (open - std::abs(turn)) * d);
                         const float rib = std::abs(std::sin(turn * 8 + 1.2f * noise(h + 7, d / 3, turn * 2)));
                         const float mesh = std::abs(std::sin(d * 1.05f));
                         const float light = 0.72f + 0.36f * ramp(0.55f, 1, rib) + 0.14f * mesh - 0.14f * turn +
                                             0.18f * ramp(1.8f, 0.4f, edge - d) + glow(px, py);
                         return std::pair{0.95f * std::clamp(in + 0.4f, 0.0f, 1.0f), light};
                     });
    }

    // A brain coral: a round dome on a flat foot, winding furrows all over it.
    void brain() const {
        shadow(r);
        const float high = p.m_.above ? r : r * (1.0f + 0.2f * roll(23));
        p.shaded(c, x - r * 1.1f, y - high * 1.1f, x + r * 1.1f, y + r * (p.m_.above ? 1.1f : 0.4f), tone(0.75f),
                 [&](float px, float py) {
                     const float dx = (px - x) / r, up = (y - py) / (py < y || p.m_.above ? high : r * 0.34f);
                     const float d = std::sqrt(dx * dx + up * up), in = (1 - d) * r;
                     // Ridges side by side, winding: where the noise crosses one of a few heights lies a furrow.
                     const float wind = noise(h + 1, px / 5.5f, py / 4.5f) * 3.2f + dx * 0.9f;
                     const float furrow = ramp(0.30f, 0.08f, std::abs(wind - static_cast<float>(floorOf(wind)) - 0.5f));
                     const float light = 1.16f - 0.3f * (dx * 0.6f - (py < y ? up : -up) * 0.45f + 0.1f) -
                                         0.3f * furrow - 0.2f * ramp(1.4f, 0.2f, in) + glow(px, py);
                     return std::pair{0.95f * std::clamp(in + 0.4f, 0.0f, 1.0f), light};
                 });
    }

    // Table coral: thin wide plates, one above the other, each with its shade below it.
    void table() const {
        shadow(r);
        const int plates = 1 + static_cast<int>(2.4f * roll(24));
        if (!p.m_.above) limb({x, y, r * 0.5f, 1}, {x, y - r * 0.5f, r * 0.35f, 1}, tone(0, 0.6f));
        for (int i = 0; i < plates; ++i) {
            const float f = static_cast<float>(i), way = roll(25) < 0.5f ? -1.0f : 1.0f;
            const float wide = r * (1.25f - 0.28f * f), flat = wide * (p.m_.above ? 0.86f : 0.36f);
            const float cx = x + (i & 1 ? way : -way) * r * 0.28f * (plates > 1),
                        cy = p.m_.above ? y + r * 0.2f * f : y - r * (0.5f + 0.48f * f);
            const std::uint32_t salt = h + 11 * static_cast<std::uint32_t>(i);
            for (int side = 0; side < 2; ++side) { // its underside, then its top
                const float down = side ? 0 : 1.9f;
                p.shaded(c, cx - wide * 1.2f, cy - flat * 1.2f + down, cx + wide * 1.2f, cy + flat * 1.2f + down,
                         side ? tone(0.5f + 0.25f * f) : tone(0.1f, 0.5f), [&](float px, float py) {
                             const float dx = (px - cx) / wide, dy = (py - cy - down) / flat;
                             const float d = std::sqrt(dx * dx + dy * dy) + 0.001f;
                             const float edge = 1 + 0.3f * (noise(salt, 9 + dx / d * 2.4f, 9 + dy / d * 2.4f) - 0.5f);
                             const float in = (edge - d) * flat;
                             float light = 1;
                             if (side)
                                 light = 0.93f - 0.12f * dx + 0.26f * ramp(1.5f, 0.5f, in) +
                                         0.2f * (noise(salt + 1, px / 1.7f, py / 1.4f) - 0.5f) + glow(px, py);
                             return std::pair{0.95f * std::clamp(in + 0.45f, 0.0f, 1.0f), light};
                         });
            }
        }
    }

    // Tubes standing together, each with a dark mouth.
    void tubes() const {
        if (p.m_.above) { // their mouths, close together
            shadow(r);
            for (int i = 0; i < 6; ++i) {
                const float turn = 1.2566f * (static_cast<float>(i) + 0.4f * roll(40 + i)), out = i < 5 ? r * 0.68f : 0;
                const float tx = x + std::cos(turn) * out, ty = y + std::sin(turn) * out,
                            wide = r * (0.30f + 0.12f * roll(46 + i));
                p.oval(c, tx, ty, wide + 0.9f, wide + 0.9f, tone(0.2f, 0.5f), 1);
                p.oval(c, tx, ty, wide, wide, tone(1, 1.15f), 1);
                p.oval(c, tx + 0.2f, ty + 0.2f, wide * 0.55f, wide * 0.55f, tone(0.4f, 0.35f), 1);
            }
            return;
        }
        shadow(r * 0.8f);
        const int count = 3 + static_cast<int>(2.9f * roll(26));
        for (int i = 0; i < count; ++i) { // from the back to the front
            const float t = static_cast<float>(i * 2 % count) / static_cast<float>(count - 1) - 0.5f, a = roll(40 + i);
            const float foot = y - r * 0.3f + r * 0.35f * static_cast<float>(i) / static_cast<float>(count);
            const float wide = r * (0.42f + 0.12f * a), high = r * (0.95f + 0.75f * a) * (1 - 0.45f * std::abs(t));
            const float bx = x + t * r * 1.2f, tx = bx + t * r * 0.8f, ty = foot - high;
            limb({bx, foot, wide * 0.8f + 1.2f, 1}, {tx, ty, wide + 1.2f, 1}, tone(0.2f, 0.55f));
            limb({bx, foot, wide * 0.8f, 1}, {tx, ty, wide, 1}, tone(0.6f));
            p.oval(c, tx, ty, wide * 0.62f, wide * 0.42f, tone(1, 1.25f), 1);
            p.oval(c, tx, ty + 0.2f, wide * 0.36f, wide * 0.24f, tone(0.4f, 0.35f), 1);
        }
    }

    // Low growth between the others: a few small knobs.
    void knobs() const {
        for (int i = 0; i < 4; ++i) {
            const float a = roll(50 + i), kx = x + (roll(54 + i) - 0.5f) * r * 1.7f,
                        ky = y - r * 0.3f + r * 0.2f * static_cast<float>(i), size = r * (0.26f + 0.2f * a);
            p.oval(c, kx + 0.6f, ky + 0.7f, size + 0.6f, size * 0.85f + 0.5f, 0x174c60, 0.55f);
            p.oval(c, kx, ky, size, size * 0.85f, tone(0.25f, 0.85f), 0.95f);
            p.oval(c, kx - size * 0.25f, ky - size * 0.3f, size * 0.5f, size * 0.4f, tone(0.6f, 1.15f), 0.8f);
        }
    }
};

// Whether a place is in a patch too small to count on the ground for what tells it.
bool smallPatch(const Piece& p, const Mark& k) {
    int out = 0;
    for (int i = 0; i < 8; ++i) {
        const float turn = 0.7854f * static_cast<float>(i);
        out += p.amountAt(k.ground, k.x + 46 * std::cos(turn), k.y + 46 * std::sin(turn)) < 0.5f;
    }
    return out >= 6;
}

void coralReefMark(const Piece& p, Canvas& c, const Mark& k) {
    static constexpr std::array<std::uint32_t, 6> kCorals = {0xcf8a7a, 0xd0a468, 0xd9cda2,
                                                             0xa787a6, 0xc27a6c, 0xb9b083};
    const float amount = p.amountAt(k.ground, k.x, k.y);
    if (amount < 0.5f) return;
    float reef = reefAt(p.m_.seed, k.x, k.y, amount);
    // A small patch where no reef happens to be gets corals all over its middle.
    if (reef < 0.02f && amount > 0.62f && smallPatch(p, k)) reef = amount - 0.6f;
    const float a = Piece::rollOf(k.h, 2), b = Piece::rollOf(k.h, 4);
    if (reef < 0.02f && (Piece::rollOf(k.h, 3) > 0.05f || reef > -0.3f)) return; // some heads stand alone on the sand
    // The reef's middle is near the surface, its edges lie deeper.
    const float veil = reef < 0 ? 0.55f : 0.66f - 0.34f * ramp(0, 0.6f, reef);
    const float tint = noise(p.m_.seed + 326, k.y / 30, k.x / 30) * 6.5f + Piece::rollOf(k.h, 6) * 2;
    Coral coral{p, c, k.x, k.y, (5.8f + 2.2f * a + 2 * b * b) * k.size, {}, veil, k.h};
    coral.color = rgb(kCorals[static_cast<std::size_t>(tint) % kCorals.size()]);
    // Each stretch of the reef has one or two sorts more than the others.
    float sort = noise(p.m_.seed + 325, k.x / 24, k.y / 24) * 1.6f + Piece::rollOf(k.h, 5) * 0.8f;
    sort -= static_cast<float>(floorOf(sort));
    if (reef >= 0 && Piece::rollOf(k.h, 7) < 0.45f)
        coral.knobs();
    else if (sort < 0.26f)
        coral.staghorn();
    else if (sort < 0.46f)
        coral.brain();
    else if (sort < 0.64f)
        coral.table();
    else if (sort < 0.82f)
        coral.fan();
    else
        coral.tubes();
}

// ---- Kelp forest

// How thick it grows: over 0 in a grove.
float groveAt(std::uint32_t seed, float x, float y) {
    return turned(seed + 330, x, y, 44, 30) * 0.7f + turned(seed + 331, y, x, 17, 15) * 0.3f - 0.4f;
}

Rgb kelpForestGround(const Spot& s) {
    const float over = 0.35f * ramp(0.0f, 0.75f, s.sea) + 0.65f * steps(s.sea, 0.14f, 0.34f, 0.56f, 0.07f);
    Rgb water = mix(rgb(0x2b6b7a), rgb(0x3a8088), ramp(0.25f, 0.75f, s.broad));
    const float grove = groveAt(s.seed, s.x, s.y) * ramp(0.4f, 0.8f, s.amount);
    water = mix(water, rgb(0x16424f), 0.8f * ramp(-0.04f, 0.12f, grove)); // the dark below the leaves
    if (grove < 0.08f) water = mix(water, rgb(0xa5d8cc), 0.17f * netAt(s.seed, s.x, s.y));
    return mix(s.under, lit(water, 1 + s.fine * 0.03f), over);
}

// The way the current bends everything around a place: slowly changing, so whole groves sway together.
float currentAt(const Piece& p, float x, float y) { return 0.9f * (noise(p.m_.seed + 332, x / 90, y / 90) - 0.35f); }

// One plant: a long stem swaying up from the bottom, with broad pointed leaves streaming off it on both sides.
struct Plant {
    float x, y, high, lean, sway, phase;
    bool above = false;
    float way = 0; // from above: where the current takes it
    Piece::Vec at(float t) const {
        if (above) { // its top floats and streams off with the current
            const float along = high * (t - 0.4f),
                        side = sway * std::sin(phase + t * 4.5f) + lean * high * 0.2f * t * t;
            return {x + along * std::cos(way) - side * std::sin(way), y + along * std::sin(way) + side * std::cos(way)};
        }
        return {x + lean * high * t * t + sway * t * std::sin(phase + t * 4.5f), y - high * t * (1 - 0.16f * lean * t)};
    }
};

// A leaf from (x, y): widest near its foot, bent, its ruffled edge and the rib along it lit.
void kelpLeaf(const Piece& p, Canvas& c, float x, float y, float turn, float length, float wide, std::uint32_t color,
              float a) {
    const float cs = std::cos(turn), sn = std::sin(turn), r = length + wide;
    p.shaded(c, x - r, y - r, x + r, y + r, color, [&](float px, float py) {
        const float dx = px - x, dy = py - y, t = (dx * cs + dy * sn) / length;
        if (t < 0 || t > 1) return std::pair{0.0f, 1.0f};
        const float off = dy * cs - dx * sn - 0.16f * length * t * t; // it droops
        const float half = wide * std::sqrt(t) * (1 - t) * 2.6f * 0.5f;
        const float light = 1 - 0.13f * off / std::max(0.7f, half) + 0.12f * ramp(0.7f, 0.1f, std::abs(off)) +
                            0.22f * netAt(p.m_.seed, px, py);
        return std::pair{a * std::clamp(half + 0.4f - std::abs(off), 0.0f, 1.0f), light};
    });
}

void kelpPlant(const Piece& p, Canvas& c, const Plant& f, const Rgb& color, float veil, float size, std::uint32_t h) {
    const Rgb deep = rgb(0x1b4d5c);
    const auto toneAt = [&](float t) {
        return mix(color, deep, std::max(veil, (f.above ? 0.6f : 0.9f) * (1 - ramp(0, 0.8f, t))));
    };
    const int leaves = std::max(4, static_cast<int>(f.high / 3.4f));
    for (int i = 1; i <= leaves; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(leaves), a = Piece::rollOf(h, 50 + i);
        const Piece::Vec v = f.at(t), before = f.at(t - 0.05f);
        const float along = std::atan2(v.y - before.y, v.x - before.x), side = i & 1 ? 1.0f : -1.0f;
        const float turn = i == leaves ? along : along + side * (0.5f + 0.35f * a);
        const float length = (9.5f + 4 * a) * (0.65f + 0.45f * std::sin(t * 2.7f)) * size;
        kelpLeaf(p, c, v.x, v.y, turn, length, (3.7f + 0.8f * a) * size,
                 shade(packed(toneAt(t)), side > 0 ? 0.9 : 1.06), 0.95f);
    }
    std::array<Tip, 13> stem;
    for (std::size_t i = 0; i < stem.size(); ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(stem.size() - 1);
        const Piece::Vec v = f.at(t);
        stem[i] = {v.x, v.y, (1.7f - 0.8f * t) * size, 0.85f};
    }
    stroke(p, c, stem, shade(packed(toneAt(0.6f)), 0.8));
}

// How far from land a leaf's top may reach.
float kelpRoom(const Piece& p, float x, float y, float high, float lean) {
    while (high > 9 &&
           std::min(offshore(p, x + lean * high, y - high), offshore(p, x + lean * high * 0.3f, y - high * 0.6f)) < 9)
        high -= 3;
    return high;
}

void kelpForestMark(const Piece& p, Canvas& c, const Mark& k) {
    const float amount = p.amountAt(k.ground, k.x, k.y);
    if (amount < 0.5f) return;
    const float grove = groveAt(p.m_.seed, k.x, k.y) * ramp(0.4f, 0.8f, amount);
    if (grove < 0.0f && Piece::rollOf(k.h, 3) > 0.08f) return;
    const float current = currentAt(p, k.x, k.y) + 0.4f * (Piece::rollOf(k.h, 4) - 0.5f);
    const float tall = (20 + 14 * Piece::rollOf(k.h, 1) + 40 * std::clamp(grove, 0.0f, 0.3f)) * k.size;
    if (p.m_.above) {
        const float hue = noise(p.m_.seed + 333, k.x / 40, k.y / 40) * 0.65f + 0.35f * Piece::rollOf(k.h, 5);
        const float way = 6.28f * noise(p.m_.seed + 332, k.x / 150, k.y / 150) + 0.7f * (Piece::rollOf(k.h, 4) - 0.5f);
        const float high = tall * 0.8f, far = high * 0.62f;
        if (std::min(offshore(p, k.x + std::cos(way) * far, k.y + std::sin(way) * far),
                     offshore(p, k.x - std::cos(way) * far * 0.6f, k.y - std::sin(way) * far * 0.6f)) < 9)
            return;
        p.oval(c, k.x + 2, k.y + 3, high * 0.4f, high * 0.4f, 0x143f4c, 0.45f, true);
        return kelpPlant(
            p, c, {k.x, k.y, high, 0.3f, 3 + 3.5f * Piece::rollOf(k.h, 7), 6.28f * Piece::rollOf(k.h, 8), true, way},
            mix(rgb(0x3b8a78), rgb(0x8f9a5c), hue), 0.1f + 0.42f * Piece::rollOf(k.h, 6), k.size, k.h);
    }
    const float below = tall * (0.15f + 0.3f * Piece::rollOf(k.h, 9)); // so that a small patch has it in its middle
    const float foot = k.y + (offshore(p, k.x, k.y + below) > 12 ? below : 0.0f);
    const float room = kelpRoom(p, k.x, foot, tall, current);
    if (room <= 9) return;
    p.oval(c, k.x + 2, foot, 9 * k.size, 4 * k.size, 0x143f4c, 0.5f, true);
    // Some stand deeper than others, and whole stretches are greener or browner.
    const float hue = noise(p.m_.seed + 333, k.x / 40, k.y / 40) * 0.65f + 0.35f * Piece::rollOf(k.h, 5);
    const float veil = 0.2f + 0.42f * Piece::rollOf(k.h, 6);
    kelpPlant(p, c, {k.x, foot, room, current, 3 + 3.5f * Piece::rollOf(k.h, 7), 6.28f * Piece::rollOf(k.h, 8)},
              mix(rgb(0x3b8a78), rgb(0x8f9a5c), hue), veil, k.size, k.h);
}

// ---- On parchment
constexpr float kPen = 1.25f;

// A pen stroke of even width through points given from (x, y).
template <std::size_t N>
void penLine(const Piece& p, Canvas& c, float x, float y, const std::array<Piece::Vec, N>& at, float a = 0.85f) {
    std::array<Tip, N> tips;
    for (std::size_t i = 0; i < N; ++i) tips[i] = {x + at[i].x, y + at[i].y, kPen, a};
    stroke(p, c, tips, kInk);
}

// The old maps' water: small waves side by side in one stroke.
void penWaves(const Piece& p, Canvas& c, float x, float y, float length, float high, int waves, float a) {
    std::array<Piece::Vec, 33> at;
    for (std::size_t i = 0; i < at.size(); ++i) {
        const float t = static_cast<float>(i) / 32;
        at[i] = {(t - 0.5f) * length, -high * std::sin(6.28318f * t * static_cast<float>(waves))};
    }
    penLine(p, c, x, y, at, a);
}

void shallowsInk(const Piece& p, Canvas& c, const Mark& k) {
    if (const float what = Piece::rollOf(k.h, 7); what > 0.42f && !alone(p, k)) {
        if (what < 0.75f) penWaves(p, c, k.x, k.y, 15 * k.size, 1.3f, 2, 0.5f);
        return;
    }
    const Bank bank = bankAt(p, k, 13, 27);
    const float r = bank.reach();
    p.shape(c, k.x - r, k.y - r, k.x + r, k.y + r, 0xd6cca6,
            [&](float x, float y) { return 0.8f * std::clamp(bank.inside(x, y) * 7, 0.0f, 1.0f); });
    // A dotted outline: from the middle outward to the edge, one dot every few pixels along it.
    const auto edgeAt = [&](float turn) {
        const float cs = std::cos(turn), sn = std::sin(turn);
        float far = r;
        while (far > 1 && bank.inside(k.x + cs * far, k.y + sn * far) < 0) far -= 0.5f;
        return Piece::Vec{k.x + cs * far, k.y + sn * far};
    };
    Piece::Vec last = edgeAt(0);
    p.oval(c, last.x, last.y, 0.85f, 0.85f, kInk, 0.8f);
    const Piece::Vec start = last;
    for (float turn = 0.02f; turn < 6.28f; turn += 0.02f) {
        const Piece::Vec at = edgeAt(turn);
        if (std::hypot(at.x - last.x, at.y - last.y) < 3.6f) continue;
        if (turn > 5 && std::hypot(at.x - start.x, at.y - start.y) < 2.6f) break;
        p.oval(c, at.x, at.y, 0.85f, 0.85f, kInk, 0.8f);
        last = at;
    }
    for (int i = 0; i < 70; ++i) { // stippled, more so on its shaded side
        const float u = (Piece::rollOf(k.h, 60 + i) * 2 - 1) * r, v = (Piece::rollOf(k.h, 140 + i) * 2 - 1) * r * 0.7f;
        const float in = bank.inside(k.x + u, k.y + v);
        if (in > 0.2f && in < 0.75f) p.oval(c, k.x + u, k.y + v, 0.7f, 0.7f, kInk, 0.5f);
    }
}

void deepOceanInk(const Piece& p, Canvas& c, const Mark& k) {
    const float a = Piece::rollOf(k.h, 1), b = Piece::rollOf(k.h, 2), length = (24 + 12 * a) * k.size;
    const int waves = a < 0.5f ? 2 : 3;
    penWaves(p, c, k.x, k.y, length, 2.1f, waves, 0.8f);
    if (b < 0.75f) penWaves(p, c, k.x + (b - 0.35f) * 18, k.y + 5.5f, length * 0.66f, 1.8f, waves - 1, 0.6f);
}

void coralReefInk(const Piece& p, Canvas& c, const Mark& k) {
    if (p.m_.above) {
        const float s = k.size * (0.9f + 0.35f * Piece::rollOf(k.h, 2)), sort = Piece::rollOf(k.h, 1);
        if (sort < 0.62f) { // a sprig to all sides, with round tips
            for (int i = 0; i < 6; ++i) {
                const float turn = 1.0472f * (static_cast<float>(i) + 0.5f * Piece::rollOf(k.h, 20 + i)),
                            far = (4 + 1.5f * Piece::rollOf(k.h, 30 + i)) * s;
                const Piece::Vec mid{std::cos(turn) * far, std::sin(turn) * far};
                penLine(p, c, k.x, k.y, std::array{Piece::Vec{0, 0}, mid});
                for (const float fork : {-0.5f, 0.5f}) {
                    const Piece::Vec end{mid.x + std::cos(turn + fork) * far * 0.7f,
                                         mid.y + std::sin(turn + fork) * far * 0.7f};
                    penLine(p, c, k.x, k.y, std::array{mid, end});
                    p.oval(c, k.x + end.x, k.y + end.y, 1.1f, 1.1f, kInk, 0.85f);
                }
            }
        } else if (sort < 0.86f) { // a round head with furrows
            p.oval(c, k.x, k.y, 6.2f * s + 1.2f, 6.2f * s + 1.2f, kInk, 0.9f);
            p.oval(c, k.x, k.y, 6.2f * s, 6.2f * s, 0xcfc6a4, 1);
            for (int i = 0; i < 3; ++i)
                penWaves(p, c, k.x, k.y + (static_cast<float>(i) - 1) * 3.2f * s, (i == 1 ? 9.0f : 6.5f) * s, 0.9f, 2,
                         0.6f);
        } else {
            penWaves(p, c, k.x, k.y, 14 * s, 1.3f, 2, 0.55f);
        }
        return;
    }
    const float kind = Piece::rollOf(k.h, 1), a = Piece::rollOf(k.h, 2), s = k.size * (0.9f + 0.35f * a), x = k.x,
                y = k.y;
    const float way = Piece::rollOf(k.h, 3) < 0.5f ? -1.0f : 1.0f;
    const auto at = [&](float px, float py) { return Piece::Vec{px * s * way, py * s}; };
    if (kind < 0.62f) { // a sprig: stems fanning out from one foot, each forked, with round tips
        for (int i = 0; i < 4; ++i) {
            const float t = static_cast<float>(i) / 3 - 0.5f,
                        turn = t * 2.3f + (Piece::rollOf(k.h, 20 + i) - 0.5f) * 0.4f;
            const float len = (6.6f - 2.4f * std::abs(t) + 2 * Piece::rollOf(k.h, 30 + i)) * s;
            const Piece::Vec mid{std::sin(turn) * len, -std::cos(turn) * len};
            penLine(p, c, x, y, std::array{Piece::Vec{t * 2, 0}, Piece::Vec{mid.x * 0.4f + t * 2, mid.y * 0.55f}, mid});
            for (const float fork : {-0.5f, 0.45f}) {
                const float far = len * 0.55f;
                const Piece::Vec end{mid.x + std::sin(turn + fork) * far, mid.y - std::cos(turn + fork) * far};
                penLine(p, c, x, y, std::array{mid, end});
                p.oval(c, x + end.x, y + end.y, 1.15f, 1.15f, kInk, 0.85f);
            }
        }
    } else if (kind < 0.86f) { // a round head with a furrow or two
        const float rx = 6.5f * s, ry = 5.4f * s;
        p.shape(c, x - rx, y - ry, x + rx, y, 0xcfc6a4, [&](float px, float py) {
            const float dx = (px - x) / rx, dy = (py - y) / ry;
            return std::clamp((1 - std::sqrt(dx * dx + dy * dy)) * ry, 0.0f, 1.0f);
        });
        std::array<Piece::Vec, 11> dome;
        for (std::size_t i = 0; i < dome.size(); ++i) {
            const float t = 3.14159f * static_cast<float>(i) / 10;
            dome[i] = {-rx * std::cos(t), -ry * std::sin(t)};
        }
        penLine(p, c, x, y, dome);
        penLine(p, c, x, y, std::array{at(-6.8f, 0), at(6.8f, 0)}, 0.7f);
        penLine(p, c, x, y, std::array{at(-3.6f, -1.6f), at(-2.4f, -3.2f), at(-0.6f, -2), at(0.8f, -3.6f)}, 0.6f);
        penLine(p, c, x, y, std::array{at(1.6f, -1.4f), at(3, -2.6f), at(4.2f, -1.4f)}, 0.6f);
    } else {
        penWaves(p, c, x, y, 14 * s, 1.3f, 2, 0.55f);
    }
}

void kelpForestInk(const Piece& p, Canvas& c, const Mark& k) {
    // Winding strands from one foot, some with a float at the top.
    const int count = 3 + static_cast<int>(2 * Piece::rollOf(k.h, 2));
    const float current = 0.35f * (0.12f + 0.42f * noise(p.m_.seed + 332, k.x / 120, k.y / 120));
    for (int i = 0; i < count; ++i) {
        const float a = Piece::rollOf(k.h, 10 + i), t = static_cast<float>(i) - static_cast<float>(count - 1) / 2;
        const float high = (19 + 5 * a - 3.4f * std::abs(t)) * k.size, phase = 1.2f + 5 * Piece::rollOf(k.h, 1) + a;
        std::array<Piece::Vec, 19> at;
        for (std::size_t j = 0; j < at.size(); ++j) {
            const float u = static_cast<float>(j) / 18;
            at[j] = {t * (1.6f + 2.6f * u) + current * high * u * u +
                         1.7f * std::min(1.0f, u * 3) * std::sin(phase + u * 9),
                     -high * u};
            if (p.m_.above) { // floating on the current
                const float way = 6.28f * noise(p.m_.seed + 332, k.x / 150, k.y / 150);
                const Piece::Vec v{at[j].y + high * 0.5f, at[j].x * 1.3f};
                at[j] = {v.x * std::cos(way) - v.y * std::sin(way), v.x * std::sin(way) + v.y * std::cos(way)};
            }
        }
        penLine(p, c, k.x, k.y, at);
        if (a > 0.45f) p.oval(c, k.x + at[18].x, k.y + at[18].y, 1.5f, 1.4f, kInk, 0.8f);
    }
}

} // namespace

Rgb swellWater(const Spot& s, std::uint32_t dark, std::uint32_t light) {
    const float sway = fbm(s.seed + 310, s.x / 120, s.y / 90) * 120;
    // The same noise a little further on tells which side of a swell it is.
    const float u = (s.x + sway * 0.5f) / 120, v = (s.y + s.x * 0.2f + sway) / 26;
    const float swell = noise(s.seed + 313, u, v), side = swell - noise(s.seed + 313, u + 0.02f, v + 0.24f);
    const Rgb water = mix(rgb(dark), rgb(light), ramp(0.2f, 0.8f, s.broad * 0.6f + swell * 0.4f));
    return lit(water, 1 + side * 0.62f + s.fine * 0.03f);
}

// Light where it stands up, dark in the trough before it.
void swellWave(const Piece& p, Canvas& c, const WaveColors& colors, float x, float y, float length, float high,
               float strong, std::uint32_t h) {
    const float from = unitOf(h) * 6.28f, tilt = (unitOf(h >> 9) - 0.5f) * 0.16f;
    const auto crestAt = [&](float u) { // 0 at the crest's own height, u from -1 to 1
        return u * length * 0.5f * tilt + high * (0.75f * u * u + 0.22f * std::sin(from + u * 4.2f));
    };
    p.shape(c, x - length / 2, y - high, x + length / 2, y + high * 3, colors.trough, [&](float px, float py) {
        const float u = (px - x) / (length / 2), d = py - y - crestAt(u), wide = high * 1.7f * (1 - u * u);
        return d < 0 || wide < 0.5f ? 0.0f : 0.6f * strong * std::min(1.0f, d) * ramp(wide, 0, d);
    });
    p.shape(c, x - length / 2, y - high * 3, x + length / 2, y + high * 2, colors.back, [&](float px, float py) {
        const float u = (px - x) / (length / 2), d = y + crestAt(u) - py, wide = high * 1.5f * (1 - u * u);
        return d < -0.5f || wide < 0.5f ? 0.0f : 0.5f * strong * std::min(1.0f, d + 0.5f) * ramp(wide, 0, d);
    });
    p.shape(c, x - length / 2, y - high * 2, x + length / 2, y + high * 2, colors.crest, [&](float px, float py) {
        const float u = (px - x) / (length / 2), wide = 0.25f + 0.95f * (1 - u * u);
        const float torn = ramp(0.2f, 0.45f, noise(h + 3, px / 9, 0.5f)); // the crest breaks off here and there
        return 0.7f * strong * torn * ramp(1, 0.7f, std::abs(u)) *
               std::clamp(wide + 0.4f - std::abs(py - y - crestAt(u)), 0.0f, 1.0f);
    });
}

const Art kShallows = [] {
    Art a;
    a.ground = shallowsGround;
    a.border = seaBorder;
    a.mark = shallowsMark;
    a.spacing = {30, 0.9f};
    a.tint = 0xb4c3b2;
    a.ink = shallowsInk;
    a.inkSpacing = {38, 0.85f};
    a.room = 20;
    return a;
}();
const Art kDeepOcean = [] {
    Art a;
    a.ground = deepOceanGround;
    a.border = seaBorder;
    a.mark = deepOceanMark;
    a.spacing = {50, 0.8f};
    a.tint = 0x88a19e;
    a.ink = deepOceanInk;
    a.inkSpacing = {44, 0.75f};
    a.room = 44;
    return a;
}();
const Art kCoralReef = [] {
    Art a;
    a.ground = coralReefGround;
    a.border = seaBorder;
    a.mark = coralReefMark;
    a.spacing = {8.5f, 0.95f};
    a.tint = 0xa9b9a4;
    a.ink = coralReefInk;
    a.inkSpacing = {29, 0.8f};
    a.room = 20;
    return a;
}();
const Art kKelpForest = [] {
    Art a;
    a.ground = kelpForestGround;
    a.border = seaBorder;
    a.mark = kelpForestMark;
    a.spacing = {13, 0.95f};
    a.tint = 0x90a88e;
    a.ink = kelpForestInk;
    a.inkSpacing = {34, 0.9f};
    a.room = 20;
    return a;
}();

} // namespace dnd::paint
