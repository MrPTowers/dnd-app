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

// What is painted in one spot, one thing over the other.
struct Brush {
    Tone& c;
    float solid = 0;

    void lay(Tone t, float a) {
        const float all = a + solid * (1 - a);
        if (all > 0) c = mix(c, t, a / all);
        solid = all;
    }
    void heap(const Row& row, int seed, const Look& tones, float x, float y, float ink) {
        const float hand = 0.7f + 0.7f * paint::noise(961, x / 4, y / 4);
        const Heap h = look(row, seed, x + (paint::fbm(962, x / 4, y / 4) - 0.5f) * 1.2f,
                            y + (paint::fbm(963, x / 4, y / 4) - 0.5f) * 1.2f, hand * 1.25f);
        const float around = std::clamp((0.5f * hand - std::fabs(h.edge)) / 0.16f + 0.5f, 0.0f, 1.0f),
                    in = std::clamp(0.5f - h.edge / 0.16f, 0.0f, 1.0f);
        lay(mix(tones.at(h.light + (paint::fbm(964, x / 5, y / 3) - 0.5f) * 0.25f), tones.ink,
                std::max(around, h.pen * in) * ink),
            std::max(in, around));
    }
};
Look foamOf(bool parchment) {
    if (parchment) return {toneOf(0xf8efd6), toneOf(0xf1e4c3), toneOf(0xdfcca0), toneOf(0xc9b184), toneOf(0x6a4830)};
    return {toneOf(0xf6faf7), toneOf(0xd3e2e2), toneOf(0x9dbac2), toneOf(0x6f96a5), toneOf(0x22323c)};
}
// Part of a ring on the water.
void ringOf(std::vector<Stroke>& out, float x, float y, float wide, float squash, float from, float turn, float w) {
    Spot last{};
    for (int k = 0; k <= 14; ++k) {
        const float a = from + turn * static_cast<float>(k) / 14;
        const Spot at{x + wide * std::cos(a), y + wide * squash * std::sin(a)};
        const auto ww = [&](int n) { return 0.05f + w * std::sin(kPi * static_cast<float>(n) / 14); };
        if (k) out.push_back({last, at, ww(k - 1), ww(k)});
        last = at;
    }
}
// A hurricane reaching down to the sea: a small cloud with a slim, bending funnel.
Model::Picture slim(float scale, bool parchment, std::uint32_t color) {
    const Look k = lookOf(parchment, color), f = foamOf(parchment);
    const Row back{{{41, 17, 11}, {29, 21, 8.5f}, {54, 20, 9.5f}}, 31, 0.20f},
        front{
            {{41, 31, 10}, {27, 31, 8.5f}, {56, 31, 9.5f}, {16, 33, 6}, {68, 33, 6.5f}, {8, 34, 3.4f}, {76, 34, 3.6f}},
            34.5f,
            0.10f},
        spray{{{37, 89, 4.6f},
               {47, 89, 4.8f},
               {30, 91, 3.6f},
               {54, 91, 3.4f},
               {42, 92, 5},
               {25, 92.5f, 2.2f},
               {59, 92.5f, 2.2f}},
              93,
              0.62f};
    std::vector<Stroke> rings;
    ringOf(rings, 42, 89, 19, 0.28f, 0.3f, 1.3f, 0.45f);
    ringOf(rings, 42, 89, 18, 0.28f, 1.9f, 1.4f, 0.45f);
    ringOf(rings, 42, 89, 25, 0.28f, 0.6f, 1.6f, 0.4f);
    ringOf(rings, 42, 89, 19, 0.28f, 3.4f, 0.7f, 0.4f);
    ringOf(rings, 42, 89, 19, 0.28f, 5.2f, 0.7f, 0.4f);
    return flat(84, 100, scale, [=](float x, float y, Tone& c) {
        Brush b{c};
        const float hand = 0.7f + 0.7f * paint::noise(951, x / 4, y / 4);
        b.lay(parchment ? k.ink : toneOf(0xe4f0ee),
              0.85f * std::clamp(0.5f - distance(rings, x, y) / 0.16f, 0.0f, 1.0f));
        const float t = (y - 32) / 57;
        if (t > -0.03f && t < 1) {
            const float mid = 42 - 9.5f * std::sin(t * 4.9f) * (0.35f + 0.65f * t) * (1 - 0.35f * t),
                        q = std::max(0.0f, 1 - t), w0 = 2.4f + 10.5f * q * q * std::sqrt(q),
                        n = std::clamp((x - mid) / w0, -1.2f, 1.2f);
            const float turn = t * (11 + 13 * t) + 0.95f * std::asin(std::clamp(n, -1.0f, 1.0f)),
                        wave = std::sin(turn * 2);
            const float d = std::fabs(x - mid) - w0 * (1 + 0.09f * wave);
            if (d < 0.7f) {
                const float v = 0.70f - 0.36f * ease(0.0f, 0.8f, n) + 0.14f * wave - 0.45f * (1 - ease(0, 0.2f, t));
                const float pen = std::clamp((0.5f * hand - std::fabs(d)) / 0.16f + 0.5f, 0.0f, 1.0f),
                            in = std::clamp(0.5f - d / 0.16f, 0.0f, 1.0f),
                            line = ease(0.95f, 0.99f, std::sin(turn * 2 + 1.9f)) *
                                   ease(0.35f, 0.5f, paint::fbm(968, x / 5, y / 3)) * 0.85f;
                b.lay(mix(k.at(v), k.ink, std::max(pen, line * in) * 0.92f), std::max(in, pen));
            }
        }
        if (y > 78) b.heap(spray, 12, f, x, y, 0.8f);
        if (y < 40) b.heap(back, 21, k, x, y, 0.92f), b.heap(front, 22, k, x, y, 0.92f);
        return b.solid;
    });
}
// A hurricane as rings of wind, one on the other, wide at the top.
Model::Picture wound(float scale, bool parchment, std::uint32_t color) {
    const Look k = lookOf(parchment, color), f = foamOf(parchment);
    struct Band {
        float x, y, w;
    };
    const std::vector<Band> bands = {{38, 80, 5.5f},     {41, 73, 8},  {45, 65, 11.5f}, {44, 55.5f, 16},
                                     {40, 44.5f, 21.5f}, {43, 32, 28}, {42, 18.5f, 35}};
    const Row spray{{{33, 86, 4.6f},
                     {43, 86, 4.8f},
                     {26, 88, 3.6f},
                     {50, 88, 3.4f},
                     {38, 89, 5},
                     {21, 89.5f, 2.2f},
                     {55, 89.5f, 2.2f}},
                    90,
                    0.62f};
    std::vector<Stroke> rings;
    ringOf(rings, 38, 87, 20, 0.28f, 0.3f, 1.3f, 0.45f);
    ringOf(rings, 38, 87, 19, 0.28f, 1.9f, 1.4f, 0.45f);
    ringOf(rings, 38, 87, 26, 0.28f, 0.6f, 1.6f, 0.4f);
    return flat(84, 98, scale, [=](float x, float y, Tone& c) {
        Brush b{c};
        const float hand = 0.7f + 0.7f * paint::noise(951, x / 4, y / 4);
        b.lay(parchment ? k.ink : toneOf(0xe4f0ee),
              0.85f * std::clamp(0.5f - distance(rings, x, y) / 0.16f, 0.0f, 1.0f));
        int i = 0;
        for (const Band& q : bands) {
            ++i;
            const float high = 3.6f + q.w * 0.20f, dx = (x - q.x) / q.w, yy = y - q.y - 0.10f * (x - q.x);
            const float wob =
                1 +
                0.16f * (paint::fbm(static_cast<std::uint32_t>(980 + i), dx * 1.3f + 9, yy / high * 1.3f + 3) - 0.5f);
            const float r = std::hypot(dx, yy / high) / wob,
                        grad = std::hypot(dx / q.w, yy / (high * high)) / std::max(r, 0.01f),
                        d = (r - 1) / std::max(grad, 0.02f);
            if (d > 0.7f) continue;
            const float in = std::clamp(0.5f - d / 0.16f, 0.0f, 1.0f),
                        pen = std::clamp((0.5f * hand - std::fabs(d)) / 0.16f + 0.5f, 0.0f, 1.0f);
            const float sweep = std::hypot(dx, (yy + high * 0.55f) / (high * 1.55f));
            float v = 0.86f - 0.42f * ease(-0.1f, 0.9f, dx) - 0.40f * ease(0.35f, 1.0f, yy / high) +
                      0.10f * std::sin(sweep * (9 + q.w * 0.35f) + (paint::fbm(985, x / 9, y / 4) - 0.5f) * 3);
            float line = ease(0.93f, 0.985f, std::sin(sweep * (9 + q.w * 0.35f) + 2 + static_cast<float>(i))) *
                         ease(0.42f, 0.55f, paint::fbm(986, x / 7, y / 4)) * 0.85f;
            if (i == static_cast<int>(bands.size())) { // looking into it
                const float e = std::hypot(dx / 0.70f, (yy + high * 0.18f) / (high * 0.56f)),
                            ed = (e - 1) * high * 0.56f;
                if (e < 1)
                    v = 0.42f - 0.42f * ease(0.1f, 0.9f, 1 - e) + 0.15f * std::sin(std::atan2(yy, dx * 4) * 3 + e * 7),
                    line = 0;
                line = std::max(line, std::clamp((0.4f * hand - std::fabs(ed)) / 0.16f + 0.5f, 0.0f, 1.0f));
            }
            b.lay(mix(k.at(v), k.ink, std::max(pen, line * in) * 0.92f), std::max(in, pen));
        }
        if (y > 76) b.heap(spray, 12, f, x, y, 0.8f);
        return b.solid;
    });
}
// A hurricane seen from the side and above, low over the sea, raining.
Model::Picture low(float scale, bool parchment, std::uint32_t color) {
    const Look k = lookOf(parchment, color);
    std::vector<Stroke> rain, rings;
    for (int i = 0; i < 95; ++i) {
        const float x = 18 + 72 * roll(i, 51), y = 27 + 12 * roll(i, 52) * (1 - std::fabs(x - 52) / 60),
                    l = 11 + 11 * roll(i, 53), w = 0.13f + 0.13f * roll(i, 54);
        rain.push_back({{x, y}, {x - l * 0.3f, y + l}, w, w * 0.4f});
    }
    for (int i = 0; i < 7; ++i)
        ringOf(rings, 48, 52, 20 + 11 * roll(i, 55), 0.25f, static_cast<float>(i) * 0.9f, 0.6f + 0.5f * roll(i, 56),
               0.4f);
    return flat(104, 66, scale, [=](float x, float y, Tone& c) {
        Brush b{c};
        const float hand = 0.7f + 0.7f * paint::noise(951, x / 4, y / 4);
        b.lay(parchment ? k.ink : toneOf(0xe4f0ee),
              0.85f * std::clamp(0.5f - distance(rings, x, y) / 0.16f, 0.0f, 1.0f));
        const float veil = std::hypot((x - 50 + (y - 30) * 0.3f) / 31, 0.0f);
        if (y > 24)
            b.lay(k.dark, (parchment ? 0.35f : 0.42f) *
                              (1 - ease(0.75f, 1.05f, veil + (paint::fbm(991, x / 2, 0) - 0.5f) * 0.3f)) *
                              (1 - ease(38, 55, y + (paint::fbm(992, x / 3, 1) - 0.5f) * 8)));
        b.lay(parchment ? k.ink : toneOf(0xbdd0d6),
              0.75f * std::clamp(0.5f - distance(rain, x, y) / 0.14f, 0.0f, 1.0f));
        const Hurricane& cloud = theHurricane();
        const auto at = [&](float px, float py) { return cloud(62 + (px - 52) * 1.12f, 50 + (py - 21) * 2.15f); };
        constexpr int kThick = 14; // fifths of a unit
        const float h = at(x, y);
        float wall = -9;
        for (int i = 1; i <= kThick; ++i) wall = std::max(wall, at(x, y - 0.2f * static_cast<float>(i)));
        const auto shape = [&](float px, float py) {
            float m = -9;
            for (int i = 0; i <= kThick; ++i) m = std::max(m, at(px, py - 0.2f * static_cast<float>(i)));
            return m;
        };
        const float all = std::max(h, wall);
        if (all < -0.5f) return b.solid;
        if (all < 0 && std::max({shape(x + 0.9f, y), shape(x - 0.9f, y), shape(x, y + 0.9f), shape(x, y - 0.9f)}) < 0)
            return b.solid;
        const float sx = shape(x + 0.3f, y) - shape(x - 0.3f, y), sy = shape(x, y + 0.3f) - shape(x, y - 0.3f);
        const float steep = std::hypot(sx, sy) / 0.6f + 0.05f,
                    st =
                        std::hypot(at(x + 0.3f, y) - at(x - 0.3f, y), at(x, y + 0.3f) - at(x, y - 0.3f)) / 0.6f + 0.05f;
        const float gx = 62 + (x - 52) * 1.12f, gy = 50 + (y - 21) * 2.15f, r = Hurricane::radius(gx, gy),
                    s = Hurricane::spoke(gx, gy);
        const Swirl turn = swirl(s, r, x, y * 2);
        const float a = std::clamp(0.5f + all / steep / 0.16f, 0.0f, 1.0f),
                    pen = std::clamp((0.5f * hand - std::fabs(all) / steep) / 0.16f + 0.5f, 0.0f, 1.0f);
        const float lip =
            wall > 0 ? std::clamp((0.26f * hand - std::fabs(h) / st) / 0.16f + 0.5f, 0.0f, 1.0f) * 0.8f : 0;
        const Tone t = h > 0 ? k.at(0.82f + 0.16f * turn.stroke - 0.2f * (1 - ease(4, 14, r)))
                             : (r < 7 ? k.at(-0.1f) : k.at(0.12f));
        b.lay(mix(t, k.ink, std::max({pen * 0.92f, lip, h > 0 ? turn.line * ease(6, 10, r) : 0.0f})), std::max(a, pen));
        return b.solid;
    });
}

} // namespace

Model::Picture storm(float scale, bool parchment, std::uint32_t color, int variant) {
    using Draw = Model::Picture (*)(float, bool, std::uint32_t);
    static constexpr Draw kStorms[] = {thundercloud, wound, slim, low, hurricane};
    return kStorms[std::clamp(variant, 0, 4)](scale, parchment, color);
}

} // namespace dnd::stamps
