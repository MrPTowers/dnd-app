// The sea where it is dangerous, in both looks: rocky shoals, pack ice, stormy sea and whirlpools.
#include "core/world_paint_art.h"

namespace dnd::paint {

namespace {

using Mark = Piece::Mark;
using Vec = Piece::Vec;
using Line = std::vector<Vec>;

constexpr float kTurn = 6.28318f;

// ---- Where things are. Rocks, floes, waves and whirls have room for themselves: each is a circle that no other one
// touches. They come in kinds, the big ones first, and the smaller ones fill the gaps those leave. It all comes from
// the seed alone; the spots of drawMarks lie close together and each draws the things right beside it.
struct Kind {
    float gap;         // one is tried for in each square of this size
    float least, most; // its radius
    float clear;       // pixels between it and any bigger one or its like
};
template <std::size_t N>
using Kinds = std::array<Kind, N>;

struct Thing {
    float x, y, r;
    std::uint32_t h;
    std::size_t kind;
    float roll(int n) const { return Piece::rollOf(h, n); }
};

constexpr float kSpotGap = 5;   // between the spots of drawMarks
constexpr float kSquash = 0.8f; // circles on the water, seen a little from above

float apart(const Thing& a, float x, float y) { return std::hypot(a.x - x, (a.y - y) / kSquash); }

// The one tried for in a square of its kind.
Thing thingAt(const Kind& of, std::uint32_t salt, std::size_t kind, int i, int j) {
    const std::uint32_t h = hashOf(salt + static_cast<std::uint32_t>(kind), i, j);
    const float x = (static_cast<float>(i) + unitOf(h) + (j & 1 ? 0.5f : 0.0f)) * of.gap;
    const float y = (static_cast<float>(j) + unitOf(h >> 16)) * of.gap;
    return {x, y, of.least + (of.most - of.least) * Piece::rollOf(h, 90), h, kind};
}

// Calls `each` with the things tried for around a place, until it returns false.
template <std::size_t N, class Each>
bool thingsNear(const Kinds<N>& kinds, std::uint32_t salt, std::size_t kind, float x, float y, float reach,
                const Each& each) {
    const Kind of = kinds[kind];
    const float gap = of.gap;
    for (int j = floorOf((y - reach) / gap); j <= floorOf((y + reach) / gap); ++j) {
        const float moved = j & 1 ? 0.5f : 0.0f;
        for (int i = floorOf((x - reach) / gap - moved); i <= floorOf((x + reach) / gap - moved); ++i)
            if (!each(thingAt(of, salt, kind, i, j))) return false;
    }
    return true;
}

// Whether a thing has its room: no bigger one in it that stands itself, and no better one of its kind.
template <std::size_t N>
bool stands(const Kinds<N>& kinds, std::uint32_t salt, const Thing& t) {
    for (std::size_t kind = 0; kind <= t.kind; ++kind) {
        const float reach = t.r + kinds[kind].most + kinds[t.kind].clear;
        const bool free = thingsNear(kinds, salt, kind, t.x, t.y, reach, [&](const Thing& o) {
            if (o.kind == t.kind && o.h <= t.h) return true;
            if (apart(o, t.x, t.y) >= t.r + o.r + kinds[t.kind].clear) return true;
            return !stands(kinds, salt, o);
        });
        if (!free) return false;
    }
    return true;
}

// Whether it's this spot that draws the thing at (x, y): of the nine around, the last to go missing toward a border.
bool draws(const Piece& p, const Mark& k, float x, float y) {
    if (std::abs(x - k.x) > 3 * kSpotGap || std::abs(y - k.y) > 3 * kSpotGap) return false;
    const int row = floorOf(y / kSpotGap);
    std::uint32_t best = 0;
    float least = 2;
    for (int j = row - 1; j <= row + 1; ++j) {
        const int col = floorOf(x / kSpotGap - (j & 1 ? 0.5f : 0.0f));
        for (int i = col - 1; i <= col + 1; ++i) {
            const std::uint32_t h = hashOf(p.m_.seed + 200 + static_cast<std::uint32_t>(k.ground), i, j);
            if (Piece::lateness(h) >= least) continue;
            least = Piece::lateness(h);
            best = h;
        }
    }
    return best == k.h;
}

// Calls `each` with the things a spot has to draw.
template <std::size_t N, class Each>
void eachThing(const Piece& p, const Mark& k, const Kinds<N>& kinds, std::uint32_t salt, const Each& each) {
    for (std::size_t kind = 0; kind < N; ++kind)
        thingsNear(kinds, salt, kind, k.x, k.y, 3 * kSpotGap, [&](const Thing& t) {
            if (draws(p, k, t.x, t.y) && stands(kinds, salt, t)) each(t);
            return true;
        });
}

// A small patch, or a gap where no big thing happens to lie, gets one where there is most of the terrain. Calls `each`
// with that place, how much of the terrain is there and how far a thing on it can reach. `from`: the amount from which
// the others are there; `kinds` of them, the first `count`, keep it away.
struct Room {
    float clear = 50;            // so far from it there is none of them
    float least = 16, most = 30; // the reach it gets
};
template <std::size_t N, class Each>
void lone(const Piece& p, const Mark& k, const Kinds<N>& kinds, std::uint32_t salt, std::size_t count, float from,
          const Each& each, const Room& room = {}) {
    constexpr float kStep = 12;
    const auto spot = [&](int i, int j) {
        const std::uint32_t h = hashOf(salt + 9, i, j);
        return Thing{(static_cast<float>(i) + unitOf(h)) * kStep, (static_cast<float>(j) + unitOf(h >> 16)) * kStep, 0,
                     h, N};
    };
    const int ci = floorOf(k.x / kStep), cj = floorOf(k.y / kStep);
    for (int j = cj - 2; j <= cj + 2; ++j)
        for (int i = ci - 2; i <= ci + 2; ++i) {
            Thing t = spot(i, j);
            if (!draws(p, k, t.x, t.y)) continue;
            const float amount = p.amountAt(k.ground, t.x, t.y);
            if (amount < 0.4f || -p.coastAt(t.x, t.y) < 16) continue;
            bool most = true;
            for (int v = -4; v <= 4 && most; ++v)
                for (int u = -4; u <= 4 && most; ++u) {
                    const Thing o = spot(i + u, j + v);
                    if (o.h == t.h || std::hypot(o.x - t.x, o.y - t.y) > 48) continue;
                    const float there = p.amountAt(k.ground, o.x, o.y);
                    most = there < amount || (there == amount && o.h < t.h);
                }
            t.r = std::min(room.most, -p.coastAt(t.x, t.y) - 4);
            for (std::size_t kind = 0; kind < count && most; ++kind)
                most = thingsNear(kinds, salt, kind, t.x, t.y, 74, [&](const Thing& o) {
                    const float far = std::hypot(o.x - t.x, o.y - t.y);
                    if (far > 74 || !stands(kinds, salt, o)) return true;
                    if (far < room.clear) return p.amountAt(k.ground, o.x, o.y) < from;
                    t.r = std::min(t.r, std::max(room.least, far - o.r - 4)); // it may be there or not
                    return true;
                });
            if (most) each(t, amount);
        }
}

// How much of a terrain's own water shows: it changes in ledges, each with a clear edge.
float ledges(float amount) {
    const auto step = [amount](float from) { return ramp(from, from + 0.07f, amount); };
    return 0.35f * ramp(0.0f, 0.75f, amount) +
           0.65f * (0.24f * step(0.14f) + 0.36f * step(0.34f) + 0.40f * step(0.56f));
}

// Noise turned a little, so that nothing follows the picture's sides.
float turned(std::uint32_t seed, float x, float y, float wide, float high) {
    return noise(seed, (x * 0.89f + y * 0.45f) / wide, (y * 0.89f - x * 0.45f) / high);
}

// Light on the bottom of clear water: soft winding streaks that meet and part, as in the other shallow seas.
float netAt(std::uint32_t seed, float x, float y) {
    const float sway = noise(seed + 301, x / 21, y / 17) * 22;
    const float one = std::abs(noise(seed + 302, (x + sway) / 21, (y - sway * 0.6f) / 9) - 0.5f);
    const float two = std::abs(noise(seed + 303, (x - sway) / 16, (y + sway * 0.7f) / 12) - 0.5f);
    return std::max(ramp(0.09f, 0, one), 0.8f * ramp(0.08f, 0, two));
}

// ---- Drawing
// How far a place is inside a closed outline, in pixels.
float insideOf(const Line& at, float x, float y) {
    float near = 1e9f;
    bool in = false;
    for (std::size_t i = 0, j = at.size() - 1; i < at.size(); j = i++) {
        const Vec a = at[i], b = at[j];
        const float ex = b.x - a.x, ey = b.y - a.y, dx = x - a.x, dy = y - a.y;
        const float t = std::clamp((dx * ex + dy * ey) / std::max(0.0001f, ex * ex + ey * ey), 0.0f, 1.0f);
        const float ox = dx - ex * t, oy = dy - ey * t;
        near = std::min(near, ox * ox + oy * oy);
        if ((a.y > y) != (b.y > y) && x < a.x + ex * (y - a.y) / ey) in = !in;
    }
    return in ? std::sqrt(near) : -std::sqrt(near);
}

struct Box {
    float x0, y0, x1, y1;
};
Box boxOf(const Line& at, float more) {
    Box b{at[0].x, at[0].y, at[0].x, at[0].y};
    for (const Vec& q : at) b = {std::min(b.x0, q.x), std::min(b.y0, q.y), std::max(b.x1, q.x), std::max(b.y1, q.y)};
    return {b.x0 - more, b.y0 - more, b.x1 + more, b.y1 + more};
}

// Fills a closed outline. `light` tells how light a place is, from there and how far inside it is.
template <class Light>
void fill(const Piece& p, Canvas& c, const Line& at, std::uint32_t color, const Light& light) {
    const Box b = boxOf(at, 1);
    p.shaded(c, b.x0, b.y0, b.x1, b.y1, color, [&](float x, float y) {
        const float in = insideOf(at, x, y);
        if (in <= -0.5f) return std::pair{0.0f, 0.0f};
        return std::pair{std::min(1.0f, in + 0.5f), light(x, y, in)};
    });
}
void fill(const Piece& p, Canvas& c, const Line& at, std::uint32_t color) {
    fill(p, c, at, color, [](float, float, float) { return 1.0f; });
}

// A stroke along points; `taper`: thin at both ends.
void stroke(const Piece& p, Canvas& c, const Line& at, float width, std::uint32_t color, float a, bool taper = false) {
    if (at.size() < 2) return;
    const Box b = boxOf(at, width / 2 + 1);
    const auto parts = static_cast<float>(at.size() - 1);
    p.shape(c, b.x0, b.y0, b.x1, b.y1, color, [&](float x, float y) {
        float best = 0;
        for (std::size_t i = 0; i + 1 < at.size(); ++i) {
            const Vec q = at[i], r = at[i + 1];
            const float ex = r.x - q.x, ey = r.y - q.y, dx = x - q.x, dy = y - q.y;
            const float t = std::clamp((dx * ex + dy * ey) / std::max(0.0001f, ex * ex + ey * ey), 0.0f, 1.0f);
            const float along = (static_cast<float>(i) + t) / parts;
            const float half = width / 2 * (taper ? std::sqrt(std::max(0.0f, 4 * along * (1 - along))) : 1);
            best = std::max(best, std::clamp(half + 0.5f - std::hypot(dx - ex * t, dy - ey * t), 0.0f, 1.0f) *
                                      std::min(1.0f, half * 2));
        }
        return a * best;
    });
}

// A smooth line through points.
Line smooth(const Line& at, int parts = 5) {
    Line out;
    const auto last = static_cast<int>(at.size()) - 1;
    const auto of = [&](int i) { return at[static_cast<std::size_t>(std::clamp(i, 0, last))]; };
    for (int i = 0; i < last; ++i)
        for (int n = 0; n < parts; ++n) {
            const float t = static_cast<float>(n) / static_cast<float>(parts);
            const Vec a = of(i - 1), b = of(i), d = of(i + 1), e = of(i + 2);
            const auto along = [t](float v0, float v1, float v2, float v3) {
                return v1 + 0.5f * t * (v2 - v0 + t * (2 * v0 - 5 * v1 + 4 * v2 - v3 + t * (3 * (v1 - v2) + v3 - v0)));
            };
            out.push_back({along(a.x, b.x, d.x, e.x), along(a.y, b.y, d.y, e.y)});
        }
    out.push_back(at.back());
    return out;
}

// Part of a flat ring on the water.
Line ringPart(float x, float y, float rx, float ry, float from, float to) {
    Line out;
    constexpr int kParts = 7;
    for (int i = 0; i <= kParts; ++i) {
        const float a = from + (to - from) * static_cast<float>(i) / kParts;
        out.push_back({x + std::cos(a) * rx, y + std::sin(a) * ry});
    }
    return out;
}

// ---- Rocky shoals
constexpr Kinds<3> kRocks = {{{52, 16, 23, 9}, {30, 7.5f, 12, 7}, {22, 4, 6.5f, 7}}};
constexpr Kinds<2> kInkRocks = {{{62, 15, 19, 10}, {36, 9, 12, 9}}};
constexpr std::uint32_t kRockSalt = 300;

// The shelf of rock under the water: over 0 on it, by how far. Where it rises highest the rocks stand out of the sea.
float shelfAt(std::uint32_t seed, float x, float y, float amount) {
    const float sway = noise(seed + 310, x / 41, y / 41) * 28;
    const float n = turned(seed + 311, x + sway, y - sway, 62, 40) * 0.70f + turned(seed + 312, y, x, 19, 15) * 0.30f;
    return (n - 0.45f - 0.40f * ramp(0.85f, 0.4f, amount)) / 0.22f;
}

Rgb rockyShoalsGround(const Spot& s) {
    Rgb water = mix(rgb(0x3b8294), rgb(0x4d97a1), ramp(0.25f, 0.75f, s.broad));
    // Dark rock under water in two steps, a ledge and what lies higher, each with its lit side to the top left.
    const float shelf = shelfAt(s.seed, s.x, s.y, s.amount);
    const float grain = turned(s.seed + 313, s.x, s.y, 5, 3.4f) - 0.5f;
    if (shelf > -0.6f) {
        const float torn = shelf + 0.45f * grain, slope = shelf - shelfAt(s.seed, s.x + 3, s.y + 4, s.amount);
        water = mix(water, rgb(0x73b1ae), 0.5f * ramp(-0.6f, -0.1f, shelf)); // paler water before it
        water = mix(water, rgb(0x2f6877), 0.85f * ramp(-0.02f, 0.10f, torn));
        water = mix(water, rgb(0x47767c), 0.75f * ramp(0.34f, 0.46f, torn));
        water = lit(water, 1 + std::clamp(-slope * 0.5f, -0.16f, 0.16f) * ramp(-0.05f, 0.1f, shelf) +
                               0.13f * grain * ramp(0, 0.2f, shelf));
    }
    water = mix(water, rgb(0xc9ece0), 0.15f * netAt(s.seed, s.x, s.y));
    return mix(s.under, lit(water, 1 + s.fine * 0.03f), ledges(s.sea));
}

// White water around something standing in it: a torn collar, thicker to one side, and a few bits thrown off it.
void foamAround(const Piece& p, Canvas& c, float x, float y, float rx, float ry, std::uint32_t h) {
    const float wide = 0.9f + rx * 0.055f, side = kTurn * Piece::rollOf(h, 200);
    const auto band = [&](float grow, float thick, float gone, std::uint32_t salt, std::uint32_t color, float a) {
        const float bx = rx + grow + thick * 2 + 2, by = ry + (grow + thick * 2) * 0.7f + 2;
        p.shape(c, x - bx, y - by, x + bx, y + by, color, [&](float px, float py) {
            const float dx = px - x, dy = py - y, d = std::hypot(dx / rx, dy / ry) + 0.001f;
            const float cs = dx / rx / d, sn = dy / ry / d;
            const float off = (d - 1) * std::hypot(dx, dy * 1.35f) / d - grow; // pixels outside the foot
            const float lump = noise(h + salt, 9 + cs * 2.4f, 9 + sn * 2.4f),
                        fine = noise(h + salt, px / 2.3f, py / 1.7f);
            const float to = thick * (0.35f + 1.2f * lump + 0.5f * (cs * std::cos(side) + sn * std::sin(side))) +
                             (fine - 0.5f) * 1.8f;
            return a * std::clamp(to - std::abs(off) + 0.5f, 0.0f, 1.0f) * ramp(gone, gone + 0.12f, lump + 0.2f * fine);
        });
    };
    p.oval(c, x, y, rx + 5, ry + 3.5f, 0x8fc6c6, 0.5f, true);
    band(1.6f, wide * 1.9f, 0.10f, 201, 0x9fcfcd, 0.6f);
    band(0.8f, wide, 0.22f, 203, 0xe9f3ef, 0.9f);
    band(wide * 2.4f + 3, 0.7f, 0.55f, 205, 0xdcebe8, 0.7f);
}

// How a rock stands: a peak with teeth beside it, a steep stack, a slab that slopes up to a sheer end, a low ledge,
// or a gate the sea has broken through.
enum class Rock { Crag, Stack, Slab, Ledge, Gate };

// A rock standing in the water: `W` half its width, `H` its height. Its foot is wet.
void seaRock(const Piece& p, Canvas& c, float x, float y, float W, float H, Rock rock, std::uint32_t h) {
    const auto roll = [h](int n) { return Piece::rollOf(h, n); };
    const bool steep = rock == Rock::Stack || rock == Rock::Gate;
    const float flip = roll(9) < 0.5f ? -1.0f : 1.0f;
    const float peak = rock == Rock::Slab ? flip * 0.62f : (roll(1) - 0.55f) * (steep ? 0.5f : 0.7f);
    const float way = peak < 0 ? 1.0f : -1.0f;
    const float slant = rock == Rock::Slab ? -0.5f * peak : (roll(2) - 0.3f) * 0.6f;
    const float steps = 3 + 2 * roll(3), low = 0.4f + 0.25f * roll(4);
    const auto high = [&](float px) {
        const float s = (px - x) / W, side = s < peak ? (peak - s) / (1 + peak) : (s - peak) / (1 - peak);
        float up = 0;
        if (side < 1) switch (rock) {
            case Rock::Crag: up = 1 - std::pow(side, 1.15f); break;
            case Rock::Stack: up = 1 - 0.32f * side - 0.68f * std::pow(side, 4.5f); break;
            case Rock::Slab: up = 1 - std::pow(side, (s - peak) * flip > 0 ? 3.0f : 1.05f); break;
            case Rock::Ledge: up = 1 - 0.25f * side - 0.75f * std::pow(side, 5.0f); break;
            case Rock::Gate: up = 1 - 0.30f * side - 0.70f * std::pow(side, 6.0f); break;
            }
        if (rock == Rock::Crag || rock == Rock::Stack) {
            const float shoulder = std::abs(s - way * 0.55f) / 0.45f; // a lower tooth beside the top
            if (shoulder < 1) up = std::max(up, low * (1 - std::pow(shoulder, steep ? 3.0f : 1.3f)));
        }
        up *= H;
        // Broken into steps, not a smooth back.
        return up + (noise(h, px / 2.6f, 1) - 0.5f) * (steep ? 4.0f : 3.2f) * std::min(1.0f, up / 7) +
               (noise(h + 6, px / 6.5f, 1) - 0.5f) * H * 0.16f * std::min(1.0f, up / 9);
    };
    const float gate = 0.10f * flip, open = 0.27f + 0.08f * roll(8); // the middle of its opening, and half as wide
    const auto hole = [&](float px, float up) {                      // pixels inside the opening
        const float s = std::abs((px - x) / W - gate) / open;
        return s >= 1 ? (1 - s) * W * open : std::min((1 - s) * W * open, H * 0.55f * std::sqrt(1 - s * s) - up);
    };
    p.shaded(c, x - W - 1, y - H * 1.1f - 3, x + W + 1, y + W * 0.2f + 2,
             packed(mix(rgb(0x8d877b), rgb(0x7d8080), roll(5))), [&](float px, float py) {
                 const float s = (px - x) / W, up = y - py;
                 const float foot = up + W * 0.18f * (1 - s * s) + (noise(h + 1, px / 3, 2) - 0.5f);
                 float inside = std::min({(high(px) - up) * (steep ? 0.45f : 0.66f), (1 - std::abs(s)) * W, foot});
                 float inner = 0; // the far wall of an opening shows in shade
                 if (rock == Rock::Gate) {
                     const float in = hole(px, up), wall = in - std::max(1.6f, W * 0.09f);
                     if (wall > 0) inside = std::min(inside, -wall + 0.5f);
                     inner = ramp(-0.4f, 0.4f, in) * ((px - x) / W > gate ? 0.25f : 0.5f);
                 }
                 const float cover = std::clamp(inside + 0.5f, 0.0f, 1.0f);
                 if (cover <= 0) return std::pair{0.0f, 0.0f};
                 // The front edge wanders down from the top; the light comes from the left of it.
                 const float down = std::clamp(1 - up / H, 0.0f, 1.2f);
                 const float edge = peak + slant * down + (noise(h + 2, py / 3.6f, 3) - 0.5f) * 0.45f * down;
                 const float across = (s - edge) * W;
                 float light = across < 0 ? 1.22f : 0.74f;
                 if (rock == Rock::Ledge) light = up > high(px) * 0.62f ? 1.26f : across < 0 ? 1.0f : 0.72f;
                 const float crack = noise(h + 3, px / 2.1f + py / 9, py / steps) - 0.5f;
                 light += crack * 0.38f - 0.10f * down;
                 light -= 0.25f * std::clamp(1.1f - std::abs(across), 0.0f, 1.0f);
                 light *= (1 - 0.42f * ramp(4.2f, 2.0f, foot + crack)) * (1 - inner); // wet
                 return std::pair{cover, Piece::kEdgeLight + (light - Piece::kEdgeLight) * ramp(0.2f, 1.3f, inside)};
             });
    // The water breaks along its foot, not where the sea runs through it.
    Line at;
    for (int i = 0; i <= 8; ++i) {
        const float s = static_cast<float>(i) / 4 - 1;
        at.push_back({x + s * W * 1.02f, y + 1.1f + W * 0.18f * (1 - s * s) + (roll(20 + i) - 0.5f) * 1.2f});
    }
    stroke(p, c, at, 1.9f, 0xeef5f1, 0.92f, true);
}

// Where shoals have rocks: on the shelf, with open water between.
bool rockHere(const Piece& p, const Thing& t, float amount) {
    if (amount < 0.42f + 0.12f * t.roll(80) || -p.coastAt(t.x, t.y) < 6 + t.r) return false;
    if (t.kind == 0 && amount < 0.97f) return true;
    return shelfAt(p.m_.seed, t.x, t.y, 1) + 0.5f * (t.roll(81) - 0.5f) > (t.kind == 0 ? 0.05f : 0.12f);
}

// A group: one big rock with lesser ones leaning around it.
void rockGroup(const Piece& p, Canvas& c, const Thing& t, float r) {
    const float a = t.roll(1), b = t.roll(2), way = t.roll(8) < 0.5f ? -1.0f : 1.0f;
    const Rock rock = a < 0.24f   ? Rock::Stack
                      : a < 0.34f ? Rock::Gate
                      : a < 0.60f ? Rock::Slab
                      : a < 0.76f ? Rock::Ledge
                                  : Rock::Crag;
    static constexpr std::array<Piece::Vec, 5> kSizes = {
        {{0.66f, 1.15f}, {0.38f, 1.75f}, {0.72f, 1.0f}, {0.84f, 0.46f}, {0.84f, 1.05f}}}; // width and height by radius
    const Vec size = kSizes[static_cast<std::size_t>(rock)];
    const float W = r * size.x * (0.92f + 0.2f * t.roll(7)), H = std::min(35.0f, r * size.y * (0.85f + 0.35f * b));
    foamAround(p, c, t.x, t.y, r * 0.95f, r * 0.40f, t.h);
    if (rock != Rock::Gate)
        seaRock(p, c, t.x + way * r * 0.56f, t.y - r * 0.24f, r * 0.34f, r * (0.45f + 0.4f * t.roll(3)),
                t.roll(4) < 0.3f ? Rock::Stack : Rock::Crag, t.h + 1);
    seaRock(p, c, t.x, t.y, W, H, rock, t.h);
    if (t.roll(5) < 0.75f)
        seaRock(p, c, t.x - way * r * 0.62f, t.y + r * 0.20f, r * 0.30f, r * (0.26f + 0.3f * t.roll(6)),
                t.roll(4) > 0.6f ? Rock::Ledge : Rock::Slab, t.h + 2);
}

void rockyShoalsMark(const Piece& p, Canvas& c, const Mark& k) {
    const std::uint32_t salt = p.m_.seed + kRockSalt;
    lone(p, k, kRocks, salt, 1, 0.55f,
         [&](const Thing& t, float amount) { rockGroup(p, c, t, std::min(t.r, 13 + 6 * ramp(0.5f, 0.85f, amount))); });
    eachThing(p, k, kRocks, salt, [&](const Thing& t) {
        const float amount = p.amountAt(k.ground, t.x, t.y);
        if (!rockHere(p, t, amount)) return;
        const float r = t.r * (0.62f + 0.38f * ramp(0.45f, 0.85f, amount)), a = t.roll(1), b = t.roll(2);
        if (t.kind == 0) {
            rockGroup(p, c, t, r);
            return;
        }
        const Rock rock = a < 0.12f ? Rock::Stack : a < 0.45f ? Rock::Slab : a < 0.65f ? Rock::Ledge : Rock::Crag;
        const float W = r * (rock == Rock::Stack ? 0.42f : 0.78f);
        const float H = r * (rock == Rock::Stack ? 1.8f : rock == Rock::Ledge ? 0.55f : 0.75f + 0.6f * b);
        foamAround(p, c, t.x, t.y, W + 0.5f, W * 0.42f, t.h);
        seaRock(p, c, t.x, t.y, W, H, rock, t.h);
    });
}

void rockyShoalsInk(const Piece& p, Canvas& c, const Mark& k) {
    const auto draw = [&](const Thing& t, float amount) {
        const float r = t.r * (0.7f + 0.3f * ramp(0.45f, 0.85f, amount)), way = t.roll(1) < 0.5f ? -1.0f : 1.0f;
        // A sharp rock: jagged outline, its right side hatched.
        const auto rock = [&](float x, float y, float W, float H, int salt) {
            const float top = (t.roll(salt) - 0.6f) * W * 0.5f;
            const Line at = {{x - W, y},
                             {x - W * 0.66f + top * 0.3f, y - H * 0.52f},
                             {x - W * 0.42f + top * 0.5f, y - H * 0.55f},
                             {x + top, y - H},
                             {x + top + W * 0.3f, y - H * 0.7f},
                             {x + W * 0.58f, y - H * (0.42f + 0.15f * t.roll(salt + 1))},
                             {x + W, y}};
            fill(p, c, at, 0xd3cdb0);
            stroke(p, c, at, 1.25f, kInk, 0.9f);
            const Line ridge = {{x + top, y - H}, {x + top + W * 0.12f, y - H * 0.6f}, {x + W * 0.05f, y - H * 0.28f}};
            stroke(p, c, ridge, 1.1f, kInk, 0.75f);
            for (int i = 0; i < 4; ++i) {
                const float f = 0.22f + 0.2f * static_cast<float>(i), from = x + top + (W - top) * f;
                p.line(c, from, y - H * (0.80f - 0.86f * f), from - W * 0.16f, y - H * 0.08f, 1.0f, kInk, 0.55f);
            }
        };
        if (t.kind == 0) rock(t.x + way * r * 0.6f, t.y - r * 0.16f, r * 0.34f, r * 0.62f, 10);
        const bool stack = t.kind == 0 && t.roll(2) < 0.5f;
        rock(t.x, t.y, r * (stack ? 0.36f : 0.52f), r * (stack ? 1.5f : 1.0f), 13);
        if (t.kind == 0) rock(t.x - way * r * 0.6f, t.y + r * 0.1f, r * 0.26f, r * 0.36f, 16);
        // Water lines at the foot, shorter farther out.
        const float wide = t.kind == 0 ? r : r * 0.72f;
        p.line(c, t.x - wide, t.y + r * 0.12f + 1.5f, t.x + wide * 0.95f, t.y + r * 0.12f + 1.5f, 1.1f, kInk, 0.75f);
        p.line(c, t.x - wide * 0.55f, t.y + r * 0.12f + 4.5f, t.x + wide * 0.75f, t.y + r * 0.12f + 4.5f, 1.0f, kInk,
               0.5f);
        p.line(c, t.x - wide * 0.2f, t.y + r * 0.12f + 7.5f, t.x + wide * 0.3f, t.y + r * 0.12f + 7.5f, 0.9f, kInk,
               0.35f);
    };
    const std::uint32_t salt = p.m_.seed + kRockSalt + 20;
    lone(p, k, kInkRocks, salt, 2, 0.5f, [&](Thing t, float amount) {
        t.kind = 0;
        t.r = 17;
        draw(t, amount);
    });
    eachThing(p, k, kInkRocks, salt, [&](const Thing& t) {
        const float amount = p.amountAt(k.ground, t.x, t.y);
        if (amount >= 0.42f + 0.12f * t.roll(80) && -p.coastAt(t.x, t.y) > 6 + t.r) draw(t, amount);
    });
}

// ---- Pack ice
constexpr Kinds<4> kFloes = {{{50, 18, 24, 1}, {28, 10, 14.5f, 1}, {15, 4.5f, 8, 1}, {9, 1.8f, 3.2f, 1.5f}}};
constexpr Kinds<3> kInkFloes = {{{54, 16, 22, 4}, {32, 9, 14, 4}, {20, 4, 7, 4}}};
constexpr std::uint32_t kFloeSalt = 330;

Rgb packIceGround(const Spot& s) {
    // Cold dark water, with slush and thin new ice on it in clear-edged sheets.
    const float sway = noise(s.seed + 339, s.x / 40, s.y / 40) * 24;
    const float slush = turned(s.seed + 340, s.x + sway, s.y - sway, 52, 27) * 0.75f +
                        turned(s.seed + 341, s.y, s.x, 15, 13) * 0.25f - 0.40f * ramp(0.95f, 0.5f, s.amount);
    Rgb water = mix(rgb(0x1f4c69), rgb(0x2a5e7c), ramp(0.25f, 0.75f, s.broad));
    water = mix(water, rgb(0x5f94ac), 0.38f * ramp(0.53f, 0.545f, slush) + 0.30f * ramp(0.62f, 0.635f, slush));
    return mix(s.under, lit(water, 1 + s.fine * 0.04f), ledges(s.sea));
}

// How large a floe is where it lies: 0 for none.
float floeScale(const Piece& p, const Mark& k, const Thing& t, std::size_t kinds) {
    const float amount = p.amountAt(k.ground, t.x, t.y);
    const bool small = t.kind + 1 == kinds;
    if (amount < (small ? 0.30f : 0.42f) + 0.2f * t.roll(80)) return 0;
    const float open = fbm(p.m_.seed + 343, t.x / 38, t.y / 30);
    if (t.kind > 0 && open < (small ? 0.46f : 0.34f)) return 0; // open water here and there
    if (-p.coastAt(t.x, t.y) < 5 + t.r * 0.6f) return 0;
    return 0.55f + 0.45f * ramp(0.4f, 0.95f, amount);
}

// The outline of a floe: as far as its neighbours leave room, with corners and nearly straight sides.
template <std::size_t N>
Line floeOutline(const Piece& p, const Thing& t, const Kinds<N>& kinds, std::uint32_t salt, float lead, float scale) {
    std::vector<Thing> near;
    for (std::size_t kind = 0; kind < N; ++kind)
        thingsNear(kinds, salt, kind, t.x, t.y, t.r * 1.9f + kinds[kind].most, [&](const Thing& o) {
            if (o.h != t.h && apart(o, t.x, t.y) < t.r * 1.9f + o.r + lead && stands(kinds, salt, o)) near.push_back(o);
            return true;
        });
    const int corners = t.r > 8.5f ? 7 + static_cast<int>(t.roll(1) * 3.9f) : 5 + static_cast<int>(t.roll(1) * 2.9f);
    const float longer = 0.32f * t.roll(2), lean = kTurn * t.roll(3);
    Line out;
    for (int i = 0; i < corners; ++i) {
        const float a = kTurn * (static_cast<float>(i) + 0.75f * t.roll(10 + i)) / static_cast<float>(corners);
        const float dx = std::cos(a), dy = std::sin(a) * kSquash;
        float reach = t.r * (1.05f + 0.36f * t.roll(30 + i) + longer * std::cos(2 * (a - lean)));
        reach = std::min(reach, 33.0f); // within what a little picture can cover
        for (int step = 0; step < 14; ++step) {
            const float x = t.x + dx * reach, y = t.y + dy * reach;
            bool free = -p.coastAt(x, y) > 4.5f;
            for (const Thing& o : near) free = free && apart(o, x, y) - o.r >= reach - t.r + lead;
            if (free) break;
            reach *= 0.93f;
        }
        out.push_back({t.x + dx * reach * scale, t.y + dy * reach * scale});
    }
    return out;
}

Line moved(Line at, float dx, float dy) {
    for (Vec& q : at) q = {q.x + dx, q.y + dy};
    return at;
}

// The part of an outline on one side of a line through (x, y), and `gap` pixels away from it.
Line cutOff(const Line& at, float x, float y, float turn, float gap) {
    const auto side = [&](const Vec& q) { return (q.x - x) * std::cos(turn) + (q.y - y) * std::sin(turn) - gap; };
    Line out;
    for (std::size_t i = 0; i < at.size(); ++i) {
        const Vec a = at[i], b = at[(i + 1) % at.size()];
        const float from = side(a), to = side(b);
        if (from >= 0) out.push_back(a);
        if ((from >= 0) != (to >= 0)) {
            const float t = from / (from - to);
            out.push_back({a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t});
        }
    }
    return out;
}

// A flat-topped iceberg, broken off a shelf of ice: a snowy top seen from above, sheer walls.
void tableBerg(const Piece& p, Canvas& c, float x, float y, float W, float H, std::uint32_t h) {
    const auto roll = [h](int n) { return Piece::rollOf(h, n); };
    const float deep = W * 0.34f, corner = x + W * (0.5f * roll(1) - 0.1f), tilt = (roll(2) - 0.5f) * H * 0.35f;
    const Vec left{x - W, y - deep}, front{corner, y + deep * 0.4f}, right{x + W, y - deep * 0.7f};
    const Vec leftTop{left.x + W * 0.04f, left.y - H - tilt}, frontTop{corner - W * 0.03f, front.y - H},
        rightTop{right.x - W * 0.05f, right.y - H + tilt}, back{x + W * (0.4f * roll(3) - 0.1f), y - deep * 2.1f - H};
    const Vec backLeft{x - W * 0.62f, back.y + deep * 0.35f - tilt * 0.6f};
    p.oval(c, x, y, W * 1.35f, W * 0.55f, 0x86c3d2, 0.5f, true);
    stroke(p, c, ringPart(x, y - deep * 0.5f, W * 1.16f, deep * 1.5f, 0.1f, 3.0f), 1.5f, 0xd9ebee, 0.8f, true);
    stroke(p, c, {left, leftTop, backLeft, back, rightTop, right, front, left}, 2.2f, 0x2f587a, 0.9f);
    const auto wall = [&](float px, float py, float) { // upright cracks
        return 1 + (noise(h, px / 2.2f, py / 16) - 0.5f) * 0.24f;
    };
    fill(p, c, {leftTop, frontTop, front, left}, 0xc3dcea, wall);
    fill(p, c, {frontTop, rightTop, right, front}, 0x7eadc9, wall);
    fill(p, c, {leftTop, backLeft, back, rightTop, frontTop}, 0xf2f7f9);
    stroke(p, c, {leftTop, frontTop, rightTop}, 1.1f, 0xffffff, 0.8f);
}

// An iceberg: a lit left face, a blue right one, two or three broken tops, standing in the water.
void iceberg(const Piece& p, Canvas& c, float x, float y, float W, float H, std::uint32_t h) {
    const auto roll = [h](int n) { return Piece::rollOf(h, n); };
    const float turn = roll(1) < 0.5f ? 1.0f : -1.0f, deep = W * 0.26f;
    const Vec left{x - W, y - deep * 0.7f}, front{x + W * (roll(2) - 0.6f) * 0.4f, y + deep * 0.5f},
        right{x + W, y - deep * 0.5f};
    const Vec peak{x + turn * W * -0.28f, y - H}, saddle{x + turn * W * 0.14f, y - H * (0.56f + 0.1f * roll(3))},
        second{x + turn * W * 0.48f, y - H * (0.62f + 0.18f * roll(4))};
    const Vec shoulderL{x - W * 0.8f, y - H * (0.34f + 0.12f * roll(5))},
        shoulderR{x + W * 0.84f, y - H * (0.28f + 0.14f * roll(6))};
    Line top =
        turn > 0 ? Line{shoulderL, peak, saddle, second, shoulderR} : Line{shoulderL, second, saddle, peak, shoulderR};
    Line all = top;
    all.push_back(right);
    all.push_back(front);
    all.push_back(left);
    // Ice under the water, and the ripple around it.
    p.oval(c, x, y + deep * 0.5f, W * 1.35f, W * 0.5f, 0x86c3d2, 0.55f, true);
    stroke(p, c, ringPart(x, y - deep * 0.1f, W * 1.14f, deep * 1.25f, 0.15f, 2.95f), 1.4f, 0xd9ebee, 0.75f, true);
    Line edge = all;
    edge.push_back(all.front());
    stroke(p, c, edge, 2.2f, 0x2f587a, 0.9f);
    const auto grain = [&](float px, float py, float) { return 1 + (noise(h, px / 2.4f, py / 5) - 0.5f) * 0.12f; };
    fill(p, c, all, 0x86b3cd, grain);
    // Facets, from the ridge down to the front corner.
    const Vec ridge = top[1], mid = top[2], far = top[3];
    const Vec knee{(front.x + mid.x) / 2 + W * 0.08f, y - H * 0.24f};
    fill(p, c, {shoulderL, ridge, knee, front, left}, 0xd0e4ee, grain);
    fill(p, c, {ridge, mid, knee}, 0xa9cbdd, grain);
    fill(p, c, {mid, far, {far.x + W * 0.06f, y - H * 0.2f}, knee}, 0xbcd8e5, grain);
    // Snow on the tops.
    fill(p, c, {shoulderL, ridge, {ridge.x + W * 0.1f, ridge.y + H * 0.2f}, {ridge.x - W * 0.2f, ridge.y + H * 0.34f}},
         0xf5f9fa);
    fill(p, c, {{far.x - W * 0.12f, far.y + H * 0.12f}, far, {far.x + W * 0.14f, far.y + H * 0.16f}}, 0xf1f7f9);
}

// One sheet of ice: its shadowy side below, its snowy top, and the ice under water around it.
void sheet(const Piece& p, Canvas& c, const Line& top, const Thing& t, float thick) {
    if (top.size() < 3) return;
    const Line side = moved(top, 0, thick);
    const Box box = boxOf(side, 4);
    if (t.kind < 3)
        p.shape(c, box.x0, box.y0, box.x1, box.y1, 0x6fb0c4,
                [&](float x, float y) { return 0.38f * ramp(-3.2f, -2.2f, insideOf(side, x, y)); });
    fill(p, c, moved(top, 0, thick + 0.6f), 0x8db7cf,
         [](float, float, float in) { return 0.42f + 0.58f * ramp(0.1f, 1.2f, in); });
    const bool snowy = t.roll(8) < 0.7f;
    const float tone = 0.965f + 0.045f * t.roll(7);
    fill(p, c, top, snowy ? 0xeaf1f4 : 0xd2e4ed, [&](float x, float y, float in) {
        const float across = ((x - t.x) + (y - t.y)) / t.r;
        // Blown snow lies on it in drifts, bare ice shows between.
        const float lie = noise(p.m_.seed + 349, (x + y * 0.4f) / 15, (y - x * 0.2f) / 6);
        const float bare = t.kind < 2 ? 0.075f * ramp(0.54f, 0.60f, lie) : 0;
        return tone - 0.03f * across - bare - 0.30f * ramp(1.0f, 0.0f, in);
    });
}

void packIceMark(const Piece& p, Canvas& c, const Mark& k) {
    const std::uint32_t salt = p.m_.seed + kFloeSalt;
    const auto draw = [&](const Thing& t, float scale) {
        const float a = t.roll(5), b = t.roll(6), r = t.r * scale;
        if (t.kind == 1 && a < 0.17f && -p.coastAt(t.x, t.y) > 24) {
            if (a < 0.07f)
                tableBerg(p, c, t.x, t.y + r * 0.45f, r * 1.25f, r * (0.7f + 0.4f * b), t.h);
            else
                iceberg(p, c, t.x, t.y + r * 0.3f, r * 1.2f, r * (1.6f + 0.8f * b), t.h);
            return;
        }
        const float lead = 1.8f + 3.4f * noise(p.m_.seed + 346, t.x / 50, t.y / 40);
        Line top = floeOutline(p, t, kFloes, salt, lead, scale);
        const float thick = t.kind == 3 ? 1.1f : t.kind == 2 ? 1.7f : 2.4f + 0.8f * b;
        if (t.kind < 2 && t.roll(9) < 0.45f) { // a bite out of its side
            Vec& q = top[static_cast<std::size_t>(t.roll(4) * 6.9f)];
            q = {t.x + (q.x - t.x) * 0.55f, t.y + (q.y - t.y) * 0.55f};
        }
        if (t.kind < 2 && a > (t.kind == 0 ? 0.68f : 0.86f)) { // broken in two, or three
            const float turn = kTurn * b, x = t.x + r * 0.35f * (t.roll(50) - 0.5f),
                        y = t.y + r * 0.3f * (t.roll(51) - 0.5f);
            const float gap = 0.9f + 0.7f * t.roll(52);
            const Line one = cutOff(top, x, y, turn, gap), other = cutOff(top, x, y, turn + kTurn / 2, gap);
            sheet(p, c, one, t, thick);
            if (t.kind == 0 && a > 0.84f) {
                const float across = turn + kTurn / 4 + 0.5f * (t.roll(53) - 0.5f);
                sheet(p, c, cutOff(other, x, y, across, gap), t, thick);
                sheet(p, c, cutOff(other, x, y, across + kTurn / 2, gap), t, thick);
            } else {
                sheet(p, c, other, t, thick);
            }
            return;
        }
        sheet(p, c, top, t, thick);
        if (t.kind == 0 && a < 0.2f) { // a ridge of broken ice where it was pressed together
            const float turn = (b - 0.5f) * 1.5f, dx = std::cos(turn) * r * 0.72f, dy = std::sin(turn) * r * 0.5f;
            Line crest, foot, shade;
            for (int i = 0; i <= 12; ++i) {
                const float f = static_cast<float>(i) / 6 - 1, bow = r * 0.10f * std::sin(f * 2.6f + kTurn * t.roll(3));
                const float up = (1 - f * f) * (1.2f + 5.2f * t.roll(60 + i) * t.roll(60 + i));
                const Vec at{t.x + dx * f, t.y + dy * f + bow};
                crest.push_back({at.x + 1.6f * (t.roll(80 + i) - 0.5f), at.y - up});
                foot.push_back({at.x, at.y + 1});
                shade.push_back({at.x + 1.8f, at.y + 1 + 0.55f * up});
            }
            crest.insert(crest.end(), foot.rbegin(), foot.rend());
            foot.insert(foot.end(), shade.rbegin(), shade.rend());
            fill(p, c, foot, 0xa3c3d6);
            // Each block has a lit left side and a blue right one.
            fill(p, c, crest, 0xf4f8fa, [&](float x, float y, float in) {
                const float along = (x - t.x) / std::max(1.0f, dx) * 3 + 0.5f;
                const float in2 = along - std::floor(along);
                return 0.98f - 0.17f * ramp(0.45f, 0.60f, in2 + (y - t.y) * 0.02f) - 0.25f * ramp(1.0f, 0.1f, in);
            });
        }
    };
    lone(p, k, kFloes, salt, 2, 0.5f, [&](Thing t, float) {
        t.kind = 0;
        t.r = 15;
        draw(t, 1);
    });
    eachThing(p, k, kFloes, salt, [&](const Thing& t) {
        if (const float scale = floeScale(p, k, t, kFloes.size()); scale > 0) draw(t, scale);
    });
}

void packIceInk(const Piece& p, Canvas& c, const Mark& k) {
    const std::uint32_t salt = p.m_.seed + kFloeSalt + 5;
    const auto draw = [&](const Thing& t, float scale) {
        const float r = t.r * scale;
        if (t.kind == 1 && t.roll(5) < 0.2f) { // an iceberg
            const float W = r * 0.9f, H = r * 1.5f, x = t.x, y = t.y + r * 0.4f;
            const Line at = {{x - W, y},
                             {x - W * 0.75f, y - H * 0.5f},
                             {x - W * 0.2f, y - H},
                             {x + W * 0.1f, y - H * 0.62f},
                             {x + W * 0.5f, y - H * 0.75f},
                             {x + W, y}};
            fill(p, c, at, 0xe9e5d2);
            stroke(p, c, at, 1.25f, kInk, 0.9f);
            stroke(p, c, {at[2], {x - W * 0.05f, y - H * 0.5f}, {x - W * 0.15f, y - 1}}, 1.0f, kInk, 0.65f);
            for (int i = 0; i < 3; ++i) {
                const float f = 0.2f + 0.24f * static_cast<float>(i);
                p.line(c, x + W * f, y - H * (0.5f - 0.3f * f), x + W * (f - 0.08f), y - 2, 1.0f, kInk, 0.5f);
            }
            p.line(c, x - W * 1.2f, y + 1, x + W * 1.25f, y + 1, 1.1f, kInk, 0.7f);
            p.line(c, x - W * 0.6f, y + 4, x + W * 0.8f, y + 4, 1.0f, kInk, 0.45f);
            return;
        }
        Line at = floeOutline(p, t, kInkFloes, salt, 5, scale);
        fill(p, c, at, 0xe9e5d2);
        at.push_back(at.front());
        stroke(p, c, at, 1.25f, kInk, 0.88f);
        // Its thickness: a second line under the side toward the viewer.
        Line under;
        for (const Vec& q : at)
            if (q.y > t.y + r * 0.2f) under.push_back({q.x, q.y + 2.8f});
        std::sort(under.begin(), under.end(), [](const Vec& a, const Vec& b) { return a.x < b.x; });
        stroke(p, c, under, 1.0f, kInk, 0.6f);
        if (t.kind == 0 && t.roll(6) < 0.6f)
            stroke(p, c,
                   {{t.x - r * 0.4f, t.y - r * 0.1f},
                    {t.x - r * 0.05f, t.y + r * 0.08f},
                    {t.x + r * 0.4f, t.y - r * 0.02f}},
                   1.0f, kInk, 0.5f);
    };
    lone(p, k, kInkFloes, salt, 2, 0.5f, [&](Thing t, float) {
        t.kind = 0;
        t.r = 14;
        draw(t, 1);
    });
    eachThing(p, k, kInkFloes, salt, [&](const Thing& t) {
        if (const float scale = floeScale(p, k, t, kInkFloes.size()); scale > 0) draw(t, scale);
    });
}

// ---- Stormy sea
constexpr Kinds<1> kBolts = {{{74, 15, 15, 10}}};
constexpr Kinds<2> kInkWaves = {{{74, 16, 21, 16}, {52, 9, 12, 12}}};
constexpr std::uint32_t kWaveSalt = 360;

// The storm turns around eyes that lie far apart: a place is turned about the nearest one, more the closer it is, so
// that whatever is drawn there winds into it. `out`: 0 in the eye, 1 where the turning ends.
struct Swirl {
    float x, y, out;
};
Swirl swirlAt(std::uint32_t seed, float x, float y) {
    constexpr float kWide = 330, kHigh = 270, kReach = 128, kLow = 0.82f; // `kLow`: seen a little from above
    const int row = floorOf(y / kHigh);
    float near = 1e9f, ex = 0, ey = 0;
    for (int j = row - 1; j <= row + 1; ++j) {
        const float shift = j & 1 ? 0.5f : 0.0f;
        const int col = floorOf(x / kWide - shift);
        for (int i = col - 1; i <= col + 1; ++i) {
            const std::uint32_t h = hashOf(seed + 371, i, j);
            const float cx = (static_cast<float>(i) + shift + 0.44f + 0.12f * unitOf(h)) * kWide,
                        cy = (static_cast<float>(j) + 0.44f + 0.12f * unitOf(h >> 16)) * kHigh;
            const float dx = x - cx, dy = (y - cy) / kLow, d = dx * dx + dy * dy;
            if (d >= near) continue;
            near = d;
            ex = cx;
            ey = cy;
        }
    }
    const float out = std::sqrt(near) / kReach;
    if (out >= 1) return {x, y, 1};
    const float turn = 6.4f * (1 - out) * (1 - out), cs = std::cos(turn), sn = std::sin(turn);
    const float dx = x - ex, dy = (y - ey) / kLow;
    return {ex + dx * cs - dy * sn, ey + (dx * sn + dy * cs) * kLow, out};
}

// How thick the clouds are: over 0 in one. Long banks that the turning draws out into arms, with a clear eye; torn
// along the wind, and thin at their edges.
float cloudAt(std::uint32_t seed, float x, float y, float amount) {
    const Swirl q = swirlAt(seed, x, y);
    const float banks = turned(seed + 372, q.x, q.y, 88, 50) * 0.62f + turned(seed + 373, q.x, q.y, 44, 17) * 0.26f +
                        turned(seed + 375, q.x, q.y, 26, 8) * 0.12f;
    return banks - 0.53f + 0.10f * ramp(1, 0.35f, q.out) - 0.7f * ramp(0.20f, 0.07f, q.out) -
           0.45f * ramp(0.85f, 0.4f, amount);
}

Rgb stormySeaGround(const Spot& s) {
    // Heavy swells, one side in the light, all driven the way the storm turns.
    const Swirl q = swirlAt(s.seed, s.x, s.y);
    const float u = q.x / 95, v = (q.y + q.x * 0.2f) / 19;
    const float swell = noise(s.seed + 374, u, v), side = swell - noise(s.seed + 374, u + 0.02f, v + 0.26f);
    Rgb water =
        lit(mix(rgb(0x1b3a4b), rgb(0x2f5a6c), ramp(0.15f, 0.85f, s.broad * 0.4f + swell * 0.6f)), 1 + side * 0.6f);
    // Foam torn into long streaks along the crests.
    const float torn = std::abs(noise(s.seed + 376, q.x / 52, q.y / 7.5f) - 0.5f);
    water = mix(water, rgb(0xb4cdd2),
                0.62f * ramp(0.075f, 0.015f, torn) * ramp(0.45f, 0.75f, swell) * ramp(0.35f, 0.7f, s.amount));
    // The clouds' shade falls to the lower right.
    water = lit(water, 1 - 0.38f * ramp(-0.06f, 0.10f, cloudAt(s.seed, s.x - 8, s.y - 11, s.amount)));
    const float cloud = cloudAt(s.seed, s.x, s.y, s.amount);
    if (cloud > -0.05f) {
        const float light = 0.34f + 1.5f * (cloud - cloudAt(s.seed, s.x - 8, s.y - 10, s.amount)) + 1.5f * cloud;
        const Rgb tone = mix(rgb(0x3b4c59), rgb(0xa9b8c0), std::clamp(light, 0.0f, 1.0f));
        water = mix(water, tone, 0.9f * ramp(-0.05f, 0.10f, cloud));
    }
    return mix(s.under, lit(water, 1 + s.fine * 0.03f), ledges(s.sea));
}

// A wave's outline on a scale of 1: up its long back, over the crest, down the curl and in under it to its foot.
struct Wave {
    Line back, curl, front; // the last two start where the one before ends
};
Wave waveOf(const Thing& t, float W, float H) {
    const float crest = 0.18f + 0.2f * t.roll(1), over = 0.30f + 0.16f * t.roll(2), hang = 0.52f + 0.16f * t.roll(3);
    const auto at = [&](float u, float v) { return Vec{t.x + u * W, t.y - v * H}; };
    Wave w;
    w.back = smooth({at(-1.0f, 0.0f), at(-0.62f, 0.13f), at(-0.28f, 0.42f), at(crest - 0.2f, 0.86f), at(crest, 1.0f)});
    w.curl = smooth({at(crest, 1.0f), at(crest + over * 0.55f, 0.98f), at(crest + over, 0.80f),
                     at(crest + over * 1.02f, hang), at(crest + over * 0.80f, hang - 0.06f)},
                    4);
    w.front = smooth({at(crest + over * 0.80f, hang - 0.06f), at(crest + over * 0.62f, hang + 0.14f),
                      at(crest + over * 0.18f, hang + 0.08f), at(crest + over * 0.05f, 0.28f),
                      at(crest + over * 0.6f, 0.06f), at(0.95f, 0.0f)},
                     4);
    return w;
}

// A place that has its thing only with enough of its sea around and clear of the coast.
bool waveHere(const Piece& p, const Thing& t, float amount) {
    return amount >= 0.45f + 0.12f * t.roll(80) && -p.coastAt(t.x, t.y) > 6 + t.r;
}

// A bolt's way down, from (x, y): crooked, its foot to one side. `high`: its height.
Line boltOf(const Thing& t, float x, float y, float high) {
    const float way = t.roll(1) < 0.5f ? -1.0f : 1.0f;
    return {{x, y},
            {x + way * high * 0.16f, y + high * 0.30f},
            {x - way * high * 0.05f, y + high * 0.40f},
            {x + way * high * 0.20f, y + high * 0.72f},
            {x + way * high * 0.06f, y + high * 0.78f},
            {x + way * high * 0.24f, y + high}};
}

// Lightning: the cloud lit up from inside, and the bolt that leaves it.
void stormySeaMark(const Piece& p, Canvas& c, const Mark& k) {
    eachThing(p, k, kBolts, p.m_.seed + kWaveSalt, [&](const Thing& t) {
        // Only from the lower edge of a cloud, so that it strikes the open water.
        const float amount = p.amountAt(k.ground, t.x, t.y), high = 30 + 10 * t.roll(3);
        if (amount < 0.75f || cloudAt(p.m_.seed, t.x, t.y - 6, amount) < 0.05f ||
            cloudAt(p.m_.seed, t.x + (t.roll(1) < 0.5f ? -5.0f : 5.0f), t.y + high * 0.8f, amount) > -0.02f)
            return;
        p.oval(c, t.x, t.y - 8, 34, 19, 0xe2e4ff, 0.75f, true);
        const Line bolt = boltOf(t, t.x, t.y - 5, high);
        stroke(p, c, bolt, 5.0f, 0xb9b8f0, 0.28f);
        stroke(p, c, bolt, 1.7f, 0xfffbe6, 1.0f);
        const Vec from = bolt[3];
        stroke(p, c, {from, {from.x - 5, from.y + 4}, {from.x - 4, from.y + 8}}, 1.0f, 0xfffbe6, 0.85f);
    });
}

// A thundercloud in pen: round heads on a flat foot, a bolt and slanting rain below.
void thunderInk(const Piece& p, Canvas& c, const Thing& t, float r) {
    const float y = t.y - r * 0.2f;
    const std::array<Vec, 5> heads = {
        {{-0.72f, 0.0f}, {-0.35f, -0.30f}, {0.12f, -0.42f}, {0.52f, -0.20f}, {0.80f, 0.02f}}};
    constexpr std::array<float, 5> kRound = {0.27f, 0.33f, 0.37f, 0.31f, 0.24f};
    for (std::size_t i = 0; i < heads.size(); ++i)
        p.oval(c, t.x + heads[i].x * r, y + heads[i].y * r, kRound[i] * r + 1.2f, kRound[i] * r + 1.2f, kInk, 0.95f);
    for (std::size_t i = 0; i < heads.size(); ++i)
        p.oval(c, t.x + heads[i].x * r, y + heads[i].y * r, kRound[i] * r, kRound[i] * r, 0xd5d6bf, 1);
    for (int i = 0; i < 3; ++i) { // a fold in its heads
        const Vec at = heads[static_cast<std::size_t>(i) + 1];
        const float x = t.x + at.x * r, up = y + at.y * r, size = kRound[static_cast<std::size_t>(i) + 1] * r;
        stroke(p, c,
               {{x + size * 0.1f, up + size * 0.55f},
                {x + size * 0.6f, up + size * 0.35f},
                {x + size * 0.75f, up - size * 0.15f}},
               1.0f, kInk, 0.55f);
    }
    const Line bolt = boltOf(t, t.x, y + r * 0.35f, r * 0.95f);
    stroke(p, c, bolt, 1.3f, kInk, 0.95f);
    for (int i = 0; i < 4; ++i) {
        const float x = t.x + r * (-0.75f + 0.5f * static_cast<float>(i) + (i > 1 ? 0.12f : 0.0f)),
                    low = y + r * (0.45f + 0.12f * t.roll(10 + i));
        p.line(c, x, low, x - r * 0.12f, low + r * 0.38f, 1.0f, kInk, 0.5f);
    }
}

// The wind in pen: broken lines that run with the storm and wind into its eyes.
float stormySeaTexture(std::uint32_t seed, float x, float y) {
    const Swirl q = swirlAt(seed, x, y);
    const auto field = [&](float px, float py) {
        const Swirl s = swirlAt(seed, px, py);
        return (s.y + 14 * noise(seed + 377, s.x / 60, s.y / 40)) / 13;
    };
    const float here = field(x, y), steep = std::hypot(field(x + 0.5f, y) - here, field(x, y + 0.5f) - here) * 2;
    const float row = std::floor(here), off = std::abs(here - row - 0.5f) / std::max(0.02f, steep);
    const float shown =
        ramp(0.52f, 0.62f, noise(seed + 378 + static_cast<std::uint32_t>(static_cast<int>(row) & 255), q.x / 46, 0.5f));
    return 0.55f * shown * std::clamp(1.1f - off, 0.0f, 1.0f) * ramp(0.06f, 0.14f, q.out);
}

void stormySeaInk(const Piece& p, Canvas& c, const Mark& k) {
    const auto draw = [&](const Thing& t, float amount) {
        if (t.kind == 0 && t.roll(70) < 0.30f) {
            thunderInk(p, c, t, t.r * (0.7f + 0.3f * ramp(0.45f, 0.9f, amount)));
            return;
        }
        const float W = t.r * (0.7f + 0.3f * ramp(0.45f, 0.9f, amount)), H = W * 0.8f;
        const Wave w = waveOf(t, W, H);
        Line all = w.back;
        all.insert(all.end(), w.curl.begin() + 1, w.curl.end());
        all.insert(all.end(), w.front.begin() + 1, w.front.end());
        fill(p, c, all, 0xd5d6bf);
        stroke(p, c, all, 1.25f, kInk, 0.9f);
        // Lines that follow its back.
        for (int i = 1; i <= (t.kind == 0 ? 3 : 1); ++i) {
            const float in = (t.kind == 0 ? 0.17f : 0.26f) * static_cast<float>(i);
            Line at;
            for (std::size_t n = 5; n + 2 * static_cast<std::size_t>(i) < w.back.size(); ++n)
                at.push_back({w.back[n].x + W * in * 0.9f, w.back[n].y + H * in * 0.35f});
            stroke(p, c, at, 1.0f, kInk, 0.55f);
        }
        p.line(c, t.x - W * 0.7f, t.y + 3, t.x + W * 0.5f, t.y + 3, 1.0f, kInk, 0.5f);
        if (t.kind == 0) p.line(c, t.x + W * 0.1f, t.y + 6, t.x + W * 1.1f, t.y + 6, 1.0f, kInk, 0.4f);
    };
    const std::uint32_t salt = p.m_.seed + kWaveSalt + 20;
    lone(p, k, kInkWaves, salt, 1, 0.55f, [&](Thing t, float amount) {
        t.kind = 0;
        t.r = 18;
        draw(t, amount);
    });
    eachThing(p, k, kInkWaves, salt, [&](const Thing& t) {
        const float amount = p.amountAt(k.ground, t.x, t.y);
        if (waveHere(p, t, amount)) draw(t, amount);
    });
}

} // namespace

const Art kRockyShoals = [] {
    Art a;
    a.ground = rockyShoalsGround;
    a.border = seaBorder;
    a.mark = rockyShoalsMark;
    a.spacing = {kSpotGap, 1.0f};
    a.tint = 0xa3bbad;
    a.ink = rockyShoalsInk;
    a.inkSpacing = {kSpotGap, 1.0f};
    a.room = 0;
    return a;
}();
const Art kPackIce = [] {
    Art a;
    a.ground = packIceGround;
    a.border = seaBorder;
    a.mark = packIceMark;
    a.spacing = {kSpotGap, 1.0f};
    a.tint = 0x9ab4b8;
    a.ink = packIceInk;
    a.inkSpacing = {kSpotGap, 1.0f};
    a.room = 0;
    return a;
}();
const Art kStormySea = [] {
    Art a;
    a.ground = stormySeaGround;
    a.border = seaBorder;
    a.mark = stormySeaMark;
    a.spacing = {kSpotGap, 1.0f};
    a.tint = 0x869a98;
    a.texture = stormySeaTexture;
    a.ink = stormySeaInk;
    a.inkSpacing = {kSpotGap, 1.0f};
    a.room = 0;
    return a;
}();

} // namespace dnd::paint
