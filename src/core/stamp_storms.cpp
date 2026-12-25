// Storms among the stamps (#261): a thundercloud and a hurricane, drawn flat.

#include "core/stamp_flat.h"
#include "core/stamp_sea.h"
#include "core/world_paint_piece.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace dnd::stamps {

namespace {

// The tones a cloud is laid on with, from its lit tops to its underside, and the ink around it.
struct Look {
    Tone light, mid, dark, deep, ink;
    Tone at(float v) const {
        Tone t = mix(deep, dark, ease(-0.12f, 0.14f, v));
        t = mix(t, mid, ease(0.24f, 0.46f, v));
        return mix(t, light, ease(0.60f, 0.86f, v));
    }
};
Look lookOf(bool parchment, std::uint32_t color) {
    const Tone c = toneOf(color);
    if (!parchment)
        return {mix(c, toneOf(0xf0ede2), 0.80f), mix(c, toneOf(0xcfd4d3), 0.42f), c, lit(c, 0.64f), toneOf(0x1f1a1c)};
    const Tone pale = toneOf(0xe9d8ae), brown = toneOf(0x9a7f5e);
    return {mix(toneOf(0xf3e7c6), c, 0.04f), mix(mix(pale, brown, 0.30f), c, 0.16f),
            mix(mix(pale, brown, 0.75f), c, 0.24f), mix(toneOf(0x7a5e42), c, 0.2f), toneOf(0x4a2a17)};
}

float roll(int i, int salt) { return paint::unitOf(paint::hashOf(900, i, salt)); }

struct Spot {
    float x, y;
};
struct Stroke { // straight, from one width to another
    Spot a, b;
    float from, to;
};
float distance(const Stroke& s, float x, float y) { // to its edge, below 0 inside
    const float dx = s.b.x - s.a.x, dy = s.b.y - s.a.y,
                t = std::clamp(((x - s.a.x) * dx + (y - s.a.y) * dy) / (dx * dx + dy * dy + 1e-6f), 0.0f, 1.0f);
    return std::hypot(x - s.a.x - dx * t, y - s.a.y - dy * t) - s.from - (s.to - s.from) * t;
}
float distance(const std::vector<Stroke>& all, float x, float y) {
    float near = 1e9f;
    for (const Stroke& s : all) near = std::min(near, distance(s, x, y));
    return near;
}

// Lightning: straight pieces with sharp corners. A branch leaves at a corner and goes on the way the bolt was going.
void lightning(std::vector<Stroke>& out, Spot from, Spot to, float width, int corners, int seed, int branches) {
    const float dx = to.x - from.x, dy = to.y - from.y, length = std::hypot(dx, dy);
    std::vector<Spot> path{from};
    for (int i = 1; i < corners; ++i) {
        const float t = (static_cast<float>(i) + (roll(seed + i, 1) - 0.5f) * 0.7f) / static_cast<float>(corners),
                    off = (i % 2 ? 1.0f : -1.0f) * length * (0.016f + 0.044f * roll(seed + i, 2));
        path.push_back({from.x + dx * t - dy / length * off, from.y + dy * t + dx / length * off});
    }
    path.push_back(to);
    const auto wide = [&](std::size_t i) {
        return width * (1 - 0.86f * static_cast<float>(i) / static_cast<float>(corners));
    };
    for (std::size_t i = 0; i + 1 < path.size(); ++i) out.push_back({path[i], path[i + 1], wide(i), wide(i + 1)});
    for (int k = 0; k < branches; ++k) {
        const std::size_t i = 1 + static_cast<std::size_t>(k) * 2 + static_cast<std::size_t>(seed % 2);
        if (i + 1 >= path.size()) break;
        const float bx = path[i].x - path[i - 1].x, by = path[i].y - path[i - 1].y, b = std::hypot(bx, by),
                    side = bx * dy - by * dx > 0 ? 1.0f : -1.0f;
        const float reach = length * (0.40f - 0.07f * static_cast<float>(k)), turn = side * 0.42f;
        const float ux = bx / b + dy / length * turn, uy = by / b - dx / length * turn, u = std::hypot(ux, uy);
        lightning(out, path[i], {path[i].x + ux / u * reach, path[i].y + uy / u * reach}, wide(i) * 0.6f,
                  branches > 2 ? 5 : 3, seed + 40 * (k + 1), branches > 2 && k < 2 ? 1 : 0);
    }
}

// A towering cloud: heaps of puffs, each row before the last, flat and dark underneath.
struct Puff {
    float x, y, r;
};
struct Row {
    std::vector<Puff> puffs;
    float base, light;
};
struct Heap { // one row, looked at in one spot
    float edge = 1e9f, pen = 0, light = 0;
};
Heap look(const Row& row, int seed, float x, float y, float hand) {
    Heap out;
    const float base = row.base + (paint::fbm(static_cast<std::uint32_t>(910 + seed), x / 7, 0) - 0.5f) * 3;
    for (std::size_t i = 0; i < row.puffs.size(); ++i) { // each before the one listed before it
        const Puff& p = row.puffs[i];
        const float dx = x - p.x, dy = y - p.y, far = std::hypot(dx, dy);
        if (far > p.r * 1.3f) continue;
        const float a = std::atan2(dy, dx), start = roll(seed * 50 + static_cast<int>(i), 5) * 3;
        const float r = p.r * (0.98f + 0.035f * std::fabs(std::sin(a * 2 + start))), d = far - r;
        out.edge = std::min(out.edge, d);
        if (d > 0.4f) continue;
        // Its rim is inked over its top, thinning out down both sides.
        const float lean = 1.1f * (roll(seed * 50 + static_cast<int>(i), 6) - 0.5f),
                    top = ease(0.05f, 0.85f, (-dy * std::cos(lean) + dx * std::sin(lean)) / std::max(far, 0.01f)),
                    pen = std::clamp((0.34f * hand * top - std::fabs(d + 0.1f)) / 0.16f + 0.5f, 0.0f, 1.0f) *
                          ease(0.0f, 0.2f, top);
        // A puff melts into the one behind it at its foot.
        const float in = std::clamp(0.5f - d / 0.16f, 0.0f, 1.0f) * (1 - ease(0.05f, 0.75f, dy / p.r)), nx = dx / r,
                    ny = dy / r;
        const float light = 0.58f - 0.20f * nx - 0.40f * ny;
        out.light += (light - out.light) * in;
        out.pen = std::max(out.pen * (1 - in), pen);
    }
    const float under = (y - base) * 0.8f;
    out.edge = std::max(out.edge, under);
    out.light += row.light - 0.56f * ease(base - 19, base - 1, y);
    return out;
}

Model::Picture thundercloud(float scale, bool parchment, std::uint32_t color) {
    const Look tones = lookOf(parchment, color);
    const std::vector<Row> rows = {
        {{{58, 40, 17}, {63, 18, 11}, {48, 25, 11}, {77, 27, 10.5f}, {37, 34, 9.5f}, {89, 36, 8.5f}, {60, 33, 11}},
         50,
         0.20f},
        {{{44, 50, 15}, {56, 43, 11}, {43, 38, 11}, {31, 43, 9.5f}, {21, 50, 8}, {12, 55, 6}, {4.5f, 57.5f, 3.4f}},
         57,
         0.08f},
        {{{84, 52, 15}, {71, 47, 10}, {83, 41, 11.5f}, {95, 47, 9.5f}, {105, 53, 7}, {113, 57.5f, 4}}, 58, 0.03f},
        {{{52, 62, 13}, {46, 54, 8}, {58, 56, 8.5f}, {36, 58, 6.5f}, {70, 59.5f, 6.5f}, {27, 61.5f, 4}, {79, 62, 3.6f}},
         62,
         -0.04f}};
    // Curls of ink where the cloud rolls over itself.
    std::vector<Stroke> curls;
    const auto curl = [&](float x, float y, float r, float from, float way) {
        Spot last{};
        for (int i = 0; i <= 18; ++i) {
            const float t = static_cast<float>(i) / 18, a = from + way * kPi * 1.8f * t, q = r * (1 - 0.74f * t);
            const Spot at{x + q * std::cos(a), y + q * 0.9f * std::sin(a)};
            const auto wide = [](float u) { return 0.03f + 0.17f * std::sin(kPi * (0.1f + 0.85f * u)); };
            if (i) curls.push_back({last, at, wide(t - 1.0f / 18), wide(t)});
            last = at;
        }
    };
    curl(66, 17, 5, -0.3f, -1), curl(41, 37, 5.2f, -2.8f, 1), curl(85, 40, 5.4f, -0.4f, -1);
    curl(97, 47, 4, -2.7f, 1), curl(22, 50, 3.8f, -0.4f, -1), curl(57, 55.5f, 3.8f, -2.7f, 1);
    std::vector<Stroke> bolts;
    lightning(bolts, {60, 58}, {47, 100}, 0.74f, 9, 7, 3);
    lightning(bolts, {90, 54}, {97, 84}, 0.48f, 7, 22, 2);
    std::vector<Stroke> rain;
    for (int i = 0; i < 92; ++i) {
        const float x = 18 + 92 * roll(i, 1), y = 57 + 17 * roll(i, 2) * (1 - std::fabs(x - 62) / 70),
                    length = 5 + 10 * roll(i, 3), w = 0.07f + 0.09f * roll(i, 4);
        rain.push_back({{x, y}, {x - length * 0.30f, y + length}, w, w * 0.3f});
    }
    const Tone drops = parchment ? tones.ink : toneOf(0xbdd0d6), core = toneOf(parchment ? 0xfdf6dc : 0xfffdf2),
               rim = parchment ? tones.ink : toneOf(0xe9b64a), shine = toneOf(parchment ? 0xfaf0cd : 0xffe9a8);
    return flat(118, 104, scale, [=](float x, float y, Tone& c) {
        float solid = 0;
        const float bolt = y > 44 ? distance(bolts, x, y) : 1e9f;
        if (y < 67) {
            const float wx = x + (paint::fbm(901, x / 5, y / 5) - 0.5f) * 1.3f,
                        wy = y + (paint::fbm(903, x / 5, y / 5) - 0.5f) * 1.3f,
                        hand = 0.6f + 0.8f * paint::noise(904, x / 4, y / 4);
            int seed = 0;
            for (const Row& row : rows) {
                const Heap h = look(row, ++seed, wx, wy, hand);
                const float wide = (0.40f - 0.14f * ease(row.base - 5, row.base, y)) * hand,
                            in = std::clamp(0.5f - h.edge / 0.16f, 0.0f, 1.0f),
                            around = std::clamp((wide - std::fabs(h.edge)) / 0.16f + 0.5f, 0.0f, 1.0f),
                            a = std::max(in, around);
                if (a <= 0) continue;
                const auto salt = static_cast<std::uint32_t>(920 + seed * 5);
                float v = h.light + (paint::fbm(salt, x / 7, y / 4) - 0.5f) * 0.26f +
                          (paint::fbm(salt + 3, (x + y * 0.4f) / 0.8f, (y - x * 0.3f) / 2.4f) - 0.5f) * 0.09f;
                Tone t = tones.at(v);
                // The lightning lights the cloud where it leaves it.
                const float glow = 0.42f * std::exp(-std::pow(std::max(0.0f, bolt) / 2.8f, 2.0f));
                t = lit(mix(t, core, glow), 0.98f + 0.04f * paint::noise(908, x * 2.2f, y * 2.2f));
                t = mix(t, tones.ink, std::max(around, h.pen * in) * 0.92f);
                c = solid > 0 ? mix(c, t, a) : t;
                solid += (1 - solid) * a;
            }
        }
        if (solid >= 1) c = mix(c, tones.ink, 0.85f * std::clamp(0.5f - distance(curls, x, y) / 0.16f, 0.0f, 1.0f));
        if (solid >= 1 || y < 50) return solid;
        // Below it: rain, and the lightning before it.
        const float wet = std::clamp(0.5f - distance(rain, x, y) / 0.14f, 0.0f, 1.0f) * (parchment ? 0.6f : 0.7f);
        Tone u = drops;
        float a = wet;
        const float halo = (parchment ? 0.0f : 0.26f) * std::exp(-std::pow(std::max(0.0f, bolt) / 1.8f, 2.0f));
        u = mix(u, shine, halo / std::max(0.01f, halo + a * (1 - halo)));
        a = halo + a * (1 - halo);
        const float outer = std::clamp((0.24f - bolt) / 0.14f + 0.5f, 0.0f, 1.0f),
                    inner = std::clamp(-bolt / 0.14f + 0.5f, 0.0f, 1.0f);
        u = mix(mix(u, rim, outer), core, inner), a = std::max(a, outer);
        const float all = solid + a * (1 - solid);
        if (all > 0) c = mix(u, c, solid / all);
        return all;
    });
}

// A hurricane from above: a thick round mass of cloud around a small clear eye, and bands of cloud curving out of it
// that break up into showers.
class Hurricane {
public:
    static constexpr float kWide = 124, kHigh = 100, kStep = 0.16f, kFlat = 0.80f;

    Hurricane() : w_(static_cast<int>(kWide / kStep) + 2), h_(static_cast<int>(kHigh / kStep) + 2) {
        tall_.reserve(static_cast<std::size_t>(w_) * static_cast<std::size_t>(h_));
        for (int y = 0; y < h_; ++y)
            for (int x = 0; x < w_; ++x)
                tall_.push_back(heightAt(static_cast<float>(x) * kStep, static_cast<float>(y) * kStep));
        clearScraps();
    }

    // How high the cloud is; below 0 there is none.
    float operator()(float x, float y) const {
        const float gx = std::clamp(x / kStep, 0.0f, static_cast<float>(w_) - 1.01f),
                    gy = std::clamp(y / kStep, 0.0f, static_cast<float>(h_) - 1.01f);
        const int ix = static_cast<int>(gx), iy = static_cast<int>(gy);
        const float fx = gx - static_cast<float>(ix), fy = gy - static_cast<float>(iy);
        const auto t = [&](int i, int j) {
            return tall_[static_cast<std::size_t>(iy + j) * static_cast<std::size_t>(w_) +
                         static_cast<std::size_t>(ix + i)];
        };
        return (t(0, 0) * (1 - fx) + t(1, 0) * fx) * (1 - fy) + (t(0, 1) * (1 - fx) + t(1, 1) * fx) * fy;
    }

    static float radius(float x, float y) { return std::hypot(x - kWide / 2, (y - kHigh / 2) / kFlat); }
    // Which way round a spot lies once the bands are wound back into spokes.
    static float spoke(float x, float y) {
        const float r = radius(x, y);
        return std::atan2((y - kHigh / 2) / kFlat, x - kWide / 2) - 2.7f * std::log(r / 10 + 0.45f);
    }

    static float puffs(std::uint32_t seed, float x, float y) { // round heads of cloud, 0..1
        const int ix = static_cast<int>(std::floor(x)), iy = static_cast<int>(std::floor(y));
        float best = 9;
        for (int j = -1; j <= 1; ++j)
            for (int i = -1; i <= 1; ++i) {
                const std::uint32_t h = paint::hashOf(seed, ix + i, iy + j);
                const float dx = static_cast<float>(ix + i) + 0.1f + 0.8f * paint::unitOf(h) - x,
                            dy = static_cast<float>(iy + j) + 0.1f + 0.8f * paint::unitOf(h >> 16) - y;
                best = std::min(best, dx * dx + dy * dy);
            }
        return std::max(0.0f, 1 - best);
    }

private:
    static float heightAt(float x, float y) {
        const float r = radius(x, y), s = spoke(x, y), cx = std::cos(s), cy = std::sin(s);
        const float wander = (paint::fbm(941, cx * 1.6f + r / 30 + 9, cy * 1.6f + 9) - 0.5f) * 1.5f;
        const float great = 0.5f + 0.5f * std::cos(s * 2 + wander),
                    lesser = 0.5f + 0.5f * std::cos(s * 5 - wander * 2 + 1);
        const float band = std::max(std::pow(great, 2.3f), 0.86f * std::pow(lesser, 1.7f));
        const float mass = 1 - ease(15, 30, r + 4 * (great - 0.5f)), reach = 1 - ease(34, 58, r - 3 * great);
        const float broken = paint::fbm(944, x / 6.5f, y / 5.2f);
        const float heads = puffs(946, x / 6.0f, y / 4.8f);
        const float bands = band * 1.25f * reach - 0.40f - 1.3f * (1 - reach) * (1 - broken) - 0.3f * (1 - reach) +
                            (broken - 0.5f) * 0.75f;
        const float body = std::max(bands, mass * 1.35f - 0.5f) + 0.12f * mass * (great - 0.5f);
        const float rough = 0.36f - 0.24f * mass;
        const float eye = 1.6f * (1 - ease(2.6f, 5.2f, r + (paint::noise(948, x / 2, y / 2) - 0.5f) * 0.9f));
        return body + rough * (heads - 0.55f) - eye;
    }

    // Bits of cloud and holes in it too small to be more than a blot of ink go.
    void clearScraps() {
        const auto wide = static_cast<std::size_t>(w_);
        std::vector<char> seen(tall_.size(), 0);
        std::vector<float> change(tall_.size(), 0);
        for (std::size_t from = 0; from < tall_.size(); ++from) {
            if (seen[from]) continue;
            const bool cloud = tall_[from] > 0;
            std::vector<std::size_t> scrap{from};
            seen[from] = 1;
            for (std::size_t i = 0; i < scrap.size(); ++i)
                for (const std::size_t next : {scrap[i] - 1, scrap[i] + 1, scrap[i] - wide, scrap[i] + wide})
                    if (next < tall_.size() && !seen[next] && (tall_[next] > 0) == cloud)
                        seen[next] = 1, scrap.push_back(next);
            if (scrap.size() > 1500) continue;
            constexpr int kRound = 14; // what lies around it follows, less and less
            for (const std::size_t at : scrap)
                for (int y = -kRound; y <= kRound; ++y)
                    for (int x = -kRound; x <= kRound; ++x) {
                        const auto to = static_cast<std::ptrdiff_t>(at) + static_cast<std::ptrdiff_t>(y) * w_ + x;
                        if (to < 0 || to >= static_cast<std::ptrdiff_t>(tall_.size())) continue;
                        const float far = std::hypot(static_cast<float>(x), static_cast<float>(y)),
                                    much = 0.55f * (1 - ease(2, static_cast<float>(kRound), far));
                        float& c = change[static_cast<std::size_t>(to)];
                        if (much > std::fabs(c)) c = cloud ? -much : much;
                    }
        }
        for (std::size_t i = 0; i < tall_.size(); ++i) tall_[i] += change[i];
    }

    int w_, h_;
    std::vector<float> tall_;
};
const Hurricane& theHurricane() {
    static const Hurricane kCloud;
    return kCloud;
}

// Brush strokes and lines of ink that follow the turning.
struct Swirl {
    float stroke, line;
};
Swirl swirl(float spoke, float r, float x, float y) {
    const float drift = (paint::fbm(955, std::cos(spoke) * 2 + r / 20 + 7, std::sin(spoke) * 2 + 7) - 0.5f) * 5;
    const float some = paint::fbm(957, x / 8, y / 8);
    return {std::sin(spoke * 7 + drift),
            ease(0.93f, 0.985f, std::sin(spoke * 12 - drift * 1.6f)) * ease(0.44f, 0.56f, some) * 0.85f};
}

Model::Picture hurricane(float scale, bool parchment, std::uint32_t color) {
    const Look tones = lookOf(parchment, color);
    return flat(Hurricane::kWide, Hurricane::kHigh, scale, [=](float x, float y, Tone& c) {
        const Hurricane& cloud = theHurricane();
        const float h = cloud(x, y), r = Hurricane::radius(x, y), s = Hurricane::spoke(x, y);
        const float steep =
            std::hypot(cloud(x + 0.3f, y) - cloud(x - 0.3f, y), cloud(x, y + 0.3f) - cloud(x, y - 0.3f)) / 0.6f + 0.02f;
        const float hand = 0.6f + 0.8f * paint::noise(951, x / 4, y / 4);
        // Laid on flat, darker along the lower right of each band, with brush strokes along the turning.
        const float wx = x + (paint::fbm(953, x / 5, y / 5) - 0.5f) * 3,
                    wy = y + (paint::fbm(954, x / 5, y / 5) - 0.5f) * 3;
        const float low =
            1 - ease(-0.05f, 0.22f,
                     r < 12 ? 1.0f : std::min(cloud(wx + 1.6f, wy + 2.0f), cloud(wx + 3.0f, wy + 3.8f) + 0.1f));
        const Swirl turn = swirl(s, r, x, y);
        const float v = 0.80f - 0.52f * low + 0.16f * turn.stroke - 0.12f * (1 - ease(4, 13, r));
        const bool near =
            h > 0 || std::max({cloud(x + 0.8f, y), cloud(x - 0.8f, y), cloud(x, y + 0.8f), cloud(x, y - 0.8f)}) > 0;
        const float pen = near ? std::clamp((0.40f * hand - std::fabs(h) / steep) / 0.16f + 0.5f, 0.0f, 1.0f) : 0.0f;
        c = mix(tones.at(v), tones.ink, std::max(pen * 0.92f, turn.line * ease(6, 10, r)));
        return std::max(std::clamp(0.5f + h / steep / 0.16f, 0.0f, 1.0f), pen);
    });
}

// The whole of a hurricane, from its top down to the sea: the turning cloud, the column under it and the spray.
Model::Picture wholeHurricane(float scale, bool parchment, std::uint32_t color) {
    const Look tones = lookOf(parchment, color);
    Look foam = tones;
    if (parchment)
        foam = {toneOf(0xf8efd6), toneOf(0xf1e4c3), toneOf(0xdfcca0), toneOf(0xc9b184), toneOf(0x7a5638)};
    else
        foam = {toneOf(0xf6faf7), toneOf(0xd3e2e2), toneOf(0x9dbac2), toneOf(0x6f96a5), toneOf(0x22323c)};
    const Row back{{{50, 110, 6}, {61, 107, 7}, {72, 110, 6}, {42, 113, 4}, {80, 113, 4}}, 118, 0.30f},
        front{{{61, 115, 6},
               {48, 115, 6.5f},
               {74, 115, 6.5f},
               {39, 116, 4.5f},
               {83, 116, 4.5f},
               {55, 118, 5},
               {67, 118, 5},
               {32, 116, 2.6f},
               {90, 116, 2.6f},
               {46, 119, 3.4f},
               {76, 119, 3.4f},
               {61, 120, 3.6f}},
              126,
              0.36f};
    // The cloud on top: a ring of puffs around the swirl, those at the back behind it, and a tail on either side.
    Row far{{}, 99, 0.16f};
    const Row rim{{{17, 31, 7},
                   {107, 30, 7.5f},
                   {25, 37, 9},
                   {100, 38, 7.5f},
                   {35, 40, 7.5f},
                   {90, 41, 10.5f},
                   {45, 44, 11},
                   {77, 44, 8},
                   {57, 46, 7.5f},
                   {67, 47, 10.5f},
                   {30, 45, 5},
                   {52, 51, 6},
                   {82, 50, 6.5f},
                   {101, 44, 4.6f},
                   {61, 54, 4.4f},
                   {39, 50, 4}},
                  57,
                  0.13f};
    for (int i = 0; i < 9; ++i) {
        const float a = kPi * (1.06f + 0.11f * static_cast<float>(i));
        far.puffs.push_back({62 + 43 * std::cos(a), 27 + 11 * std::sin(a), 4.2f + 4.6f * roll(i, 41)});
    }
    const Row tails{
        {{11, 37, 5.5f}, {4.5f, 40, 3.4f}, {113, 36, 6}, {119.5f, 40, 3.6f}, {19, 41, 5}, {106, 41, 5}}, 41.5f, 0.10f};
    std::vector<Stroke> rain, rings;
    for (int i = 0; i < 120; ++i) {
        const float x = 14 + 100 * roll(i, 11), y = 40 + 26 * roll(i, 12) * (1 - std::fabs(x - 62) / 80),
                    length = 6 + 11 * roll(i, 13), w = 0.07f + 0.09f * roll(i, 14);
        rain.push_back({{x, y}, {x - length * 0.34f, y + length}, w, w * 0.3f});
    }
    for (int i = 0; i < 9; ++i) { // broken rings on the water
        const float wide = 27 + 5.5f * std::floor(static_cast<float>(i) / 3), from = 6.28f * roll(i, 21),
                    turn = 0.7f + 0.9f * roll(i, 22);
        Spot last{};
        for (int k = 0; k <= 14; ++k) {
            const float a = from + turn * static_cast<float>(k) / 14;
            const Spot at{61 + wide * std::cos(a), 116 + wide * 0.27f * std::sin(a)};
            const auto w = [](int n) { return 0.04f + 0.30f * std::sin(kPi * static_cast<float>(n) / 14); };
            if (k) rings.push_back({last, at, w(k - 1), w(k)});
            last = at;
        }
    }
    for (int i = 0; i < 46; ++i) { // drops flung up around the column's foot
        const float side = i % 2 ? 1.0f : -1.0f, out = 10 + 24 * roll(i, 31), up = 3 + 15 * roll(i, 32),
                    w = 0.12f + 0.24f * roll(i, 33);
        const Spot at{61 + side * out, 112 - up * (1 - out / 46)};
        rings.push_back({at, {at.x + side * 1.5f, at.y - 1.3f + out * 0.05f}, w, w * 0.4f});
    }
    const Tone drops = parchment ? tones.ink : toneOf(0xbdd0d6), ripple = parchment ? tones.ink : toneOf(0xe4f0ee);
    return flat(124, 130, scale, [=](float x, float y, Tone& c) {
        float solid = 0;
        const auto lay = [&](Tone t, float a) { // over what is there
            const float all = a + solid * (1 - a);
            if (all > 0) c = mix(c, t, a / all);
            solid = all;
        };
        const float hand = 0.6f + 0.8f * paint::noise(961, x / 4, y / 4);
        const auto heap = [&](const Row& row, int seed, const Look& look2, float ink) {
            const Heap h = look(row, seed, x + (paint::fbm(962, x / 3, y / 3) - 0.5f) * 1.6f,
                                y + (paint::fbm(963, x / 3, y / 3) - 0.5f) * 1.6f, hand);
            const float around = std::clamp((0.38f * hand - std::fabs(h.edge)) / 0.16f + 0.5f, 0.0f, 1.0f),
                        in = std::clamp(0.5f - h.edge / 0.16f, 0.0f, 1.0f);
            const Tone t = look2.at(h.light + (paint::fbm(964, x / 3, y / 2) - 0.5f) * 0.3f);
            lay(mix(t, look2.ink, std::max(around, h.pen * in) * ink), std::max(in, around));
        };
        if (y > 36 && y < 96) lay(drops, 0.6f * std::clamp(0.5f - distance(rain, x, y) / 0.14f, 0.0f, 1.0f));
        if (y > 90) {
            lay(ripple, 0.8f * std::clamp(0.5f - distance(rings, x, y) / 0.16f, 0.0f, 1.0f));
            heap(back, 11, foam, 0.7f);
        }
        if (y > 30 && y < 119) {
            // The column: wide under the cloud, narrow at the sea, with cloud wound around it.
            const float t = (y - 34) / 83, middle = 62 + 5.0f * std::sin(t * 5.2f) * t * (1.25f - t);
            const float near = std::clamp((x - middle) / (6 + 24 * std::pow(std::max(0.0f, 1 - t), 2.3f)), -1.3f, 1.3f);
            const float turn = t * (15 + 9 * t) + 0.95f * std::asin(std::clamp(near, -1.0f, 1.0f));
            const float roll2 = std::sin(turn * 2 + (paint::fbm(965, t * 9, near) - 0.5f) * 2.4f);
            const float half = (6 + 24 * std::pow(std::max(0.0f, 1 - t), 2.3f)) *
                               (1 + 0.075f * roll2 + 0.10f * (paint::fbm(966, near * 3 + 5, y / 3.2f) - 0.5f));
            const float d = std::fabs(x - middle) - half;
            if (d < 0.6f) {
                const float u = std::clamp((x - middle) / half, -1.0f, 1.0f),
                            strand = paint::fbm(967, turn * 2.6f + 40, u * 1.6f + 9) - 0.5f;
                const float light = 0.64f - 0.34f * ease(0.15f, 0.9f, u) + 0.16f * roll2 + 0.30f * strand -
                                    0.50f * (1 - ease(0.02f, 0.30f, t)) + 0.12f * t;
                const float wind = std::sin(turn * 2 + (paint::fbm(965, t * 9, near) - 0.5f) * 2.4f + 1.9f),
                            fine = std::sin(turn * 7 + strand * 5);
                const float pen = std::clamp((0.42f * hand - std::fabs(d)) / 0.16f + 0.5f, 0.0f, 1.0f),
                            crease =
                                ease(0.955f, 0.995f, wind) * ease(0.35f, 0.6f, paint::fbm(968, x / 6, y / 3)) * 0.8f,
                            hair = ease(0.93f, 1, fine) * ease(0.45f, 0.65f, paint::fbm(969, x / 5, y / 4)) * 0.45f;
                const float in = std::clamp(0.5f - d / 0.16f, 0.0f, 1.0f);
                lay(mix(tones.at(light), tones.ink, std::max({pen * 0.92f, crease * in, hair * in})),
                    std::max(in, pen));
            }
        }
        if (y > 106) heap(front, 12, foam, 0.7f);
        if (y < 60) { // the cloud on top
            heap(tails, 13, tones, 0.92f), heap(far, 14, tones, 0.92f);
            const float px = (x - 62) / 45, py = (y - 28) / 13.5f, r = std::hypot(px, py) * 40 + 0.01f;
            if (r < 41) {
                const float s = std::atan2(py, px) - 2.7f * std::log(r / 10 + 0.45f);
                const Swirl turn = swirl(s, r, x, y * 2);
                const float eye = 1 - ease(3.4f, 4.4f, r);
                const float v =
                    0.80f + 0.18f * turn.stroke - 0.30f * (1 - ease(4, 16, r)) - 0.25f * ease(28, 40, r) * py;
                lay(mix(mix(tones.at(v), tones.ink, turn.line * ease(6, 10, r)), tones.ink, eye * 0.85f), 1);
            }
            heap(rim, 15, tones, 0.92f);
        }
        return solid;
    });
}

} // namespace

Model::Picture storm(float scale, bool parchment, std::uint32_t color, int variant) {
    if (variant == 2) return wholeHurricane(scale, parchment, color);
    return variant ? hurricane(scale, parchment, color) : thundercloud(scale, parchment, color);
}

} // namespace dnd::stamps
