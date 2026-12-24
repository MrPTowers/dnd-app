#include "core/world_paint.h"

#include "core/map_canvas.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <thread>

namespace dnd {

namespace {

const std::array<GroundInfo, kGroundCount> kGrounds = {{{"grass", "Grassland"},
                                                        {"forest", "Forest"},
                                                        {"jungle", "Jungle"},
                                                        {"savanna", "Savanna"},
                                                        {"farmland", "Farmland"},
                                                        {"swamp", "Swamp"},
                                                        {"hills", "Hills"},
                                                        {"rock", "Rock"},
                                                        {"desert", "Desert"},
                                                        {"badlands", "Badlands"},
                                                        {"tundra", "Tundra"},
                                                        {"snow", "Snow"},
                                                        {"ice", "Ice"},
                                                        {"volcanic", "Volcanic"},
                                                        {"wasteland", "Wasteland"},
                                                        {"pine-forest", "Pine forest"},
                                                        {"mixed-woods", "Mixed woods"}}};

constexpr float kCell = static_cast<float>(kPaintCell);

std::uint32_t hashOf(std::uint32_t seed, int x, int y) {
    std::uint32_t h =
        seed * 374761393u + static_cast<std::uint32_t>(x) * 668265263u + static_cast<std::uint32_t>(y) * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
float unitOf(std::uint32_t h) { return static_cast<float>(h & 0xffff) / 65536.0f; }

int floorOf(float v) {
    const int i = static_cast<int>(v);
    return v < static_cast<float>(i) ? i - 1 : i;
}

float noise(std::uint32_t seed, float x, float y) { // 0..1
    const int ix = floorOf(x), iy = floorOf(y);
    const float fx = x - static_cast<float>(ix), fy = y - static_cast<float>(iy);
    const float sx = fx * fx * (3 - 2 * fx), sy = fy * fy * (3 - 2 * fy);
    const float a = unitOf(hashOf(seed, ix, iy)), b = unitOf(hashOf(seed, ix + 1, iy)),
                c = unitOf(hashOf(seed, ix, iy + 1)), d = unitOf(hashOf(seed, ix + 1, iy + 1));
    const float top = a + (b - a) * sx, bottom = c + (d - c) * sx;
    return top + (bottom - top) * sy;
}
float fbm(std::uint32_t seed, float x, float y) { // three octaves, 0..1
    return (noise(seed, x, y) * 4 + noise(seed + 1, x * 2.03f, y * 2.03f) * 2 + noise(seed + 2, x * 4.1f, y * 4.1f)) /
           7;
}

// Cells of a jittered grid: how far to the nearest border between two, and which cell it is.
struct Cells {
    float edge = 0;
    std::uint32_t id = 0;
};
Cells cells(std::uint32_t seed, float x, float y) {
    const int ix = floorOf(x), iy = floorOf(y);
    float first = 9, second = 9;
    Cells out;
    for (int j = -1; j <= 1; ++j)
        for (int i = -1; i <= 1; ++i) {
            const std::uint32_t h = hashOf(seed, ix + i, iy + j);
            const float dx = static_cast<float>(ix + i) + 0.15f + 0.7f * unitOf(h) - x;
            const float dy = static_cast<float>(iy + j) + 0.15f + 0.7f * unitOf(h >> 16) - y;
            const float d = std::sqrt(dx * dx + dy * dy);
            if (d < first) {
                second = first;
                first = d;
                out.id = h;
            } else if (d < second) {
                second = d;
            }
        }
    out.edge = second - first;
    return out;
}

struct Rgb {
    float r = 0, g = 0, b = 0;
};
constexpr Rgb rgb(std::uint32_t c) {
    return {static_cast<float>(c >> 16 & 255), static_cast<float>(c >> 8 & 255), static_cast<float>(c & 255)};
}
std::uint32_t packed(const Rgb& c) {
    const auto part = [](float v) { return static_cast<std::uint32_t>(std::clamp(v + 0.5f, 0.0f, 255.0f)); };
    return part(c.r) << 16 | part(c.g) << 8 | part(c.b);
}
Rgb mix(const Rgb& a, const Rgb& b, float k) {
    return {a.r + (b.r - a.r) * k, a.g + (b.g - a.g) * k, a.b + (b.b - a.b) * k};
}
Rgb lit(const Rgb& a, float k) { return {a.r * k, a.g * k, a.b * k}; }
float ramp(float from, float to, float v) { // 0 at `from`, 1 at `to`, smooth
    const float t = std::clamp((v - from) / (to - from), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

// How light a slope is, lit from the top left, for a height made of noise.
float relief(std::uint32_t seed, float x, float y, float step) {
    return fbm(seed, x, y) - fbm(seed, x + step, y + step);
}

Cells fieldAt(PaintLook look, std::uint32_t seed, float x, float y) {
    if (look == PaintLook::Ink) return cells(seed + 16, x / 46, y / 46);
    const float wx = x + 14 * noise(seed + 14, x / 50, y / 50), wy = y + 14 * noise(seed + 15, x / 50, y / 50);
    return cells(seed + 16, wx / 46, wy / 46);
}

// A place on painted ground: `amount` is how much of the terrain is there, 1 away from its borders.
struct Spot {
    std::uint32_t seed;
    float x, y, amount;
    float broad, fine; // noise: 0..1 over a wide stretch, and -0.5..0.5 from pixel to pixel
    Rgb base(std::uint32_t dark, std::uint32_t light, float grain) const {
        return lit(mix(rgb(dark), rgb(light), ramp(0.25f, 0.75f, broad)), 1 + fine * grain);
    }
};

Rgb grassGround(const Spot& s) {
    const std::uint32_t seed = s.seed;
    const float x = s.x, y = s.y;
    return lit(s.base(0x6f8f45, 0x8fab58, 0.10f), 1 + relief(seed + 13, x / 40, y / 40, 0.2f) * 0.5f);
}

Rgb savannaGround(const Spot& s) { return s.base(0xb59f55, 0xcdb768, 0.14f); }

Rgb farmlandGround(const Spot& s) {
    const std::uint32_t seed = s.seed;
    const float x = s.x, y = s.y;
    const float wx = x + 14 * noise(seed + 14, x / 50, y / 50), wy = y + 14 * noise(seed + 15, x / 50, y / 50);
    const Cells field = fieldAt(PaintLook::Painted, seed, x, y);
    static constexpr std::array<std::uint32_t, 5> kCrops = {0xc9b55e, 0x9fae55, 0xb58f52, 0x87a04e, 0xd6c777};
    const Rgb crop = rgb(kCrops[field.id % kCrops.size()]);
    const float turn = unitOf(field.id >> 8) * 3.14159f;
    const float rows = std::sin((wx * std::cos(turn) + wy * std::sin(turn)) * 1.15f);
    return mix(rgb(0x5c6f36), lit(crop, 1 + rows * 0.07f + s.fine * 0.08f), ramp(0.03f, 0.10f, field.edge));
}

Rgb swampGround(const Spot& s) {
    const std::uint32_t seed = s.seed;
    const float x = s.x, y = s.y;
    const float pool = ramp(0.56f, 0.64f, fbm(seed + 17, x / 26, y / 17));
    return mix(s.base(0x545c37, 0x6a7244, 0.16f), lit(rgb(0x3b5450), 1 + s.fine * 0.05f), pool);
}

Rgb desertGround(const Spot& s) {
    const std::uint32_t seed = s.seed;
    const float x = s.x, y = s.y;
    const float wave = y / 7 + 5 * fbm(seed + 20, x / 70, y / 70) + x / 60;
    const float dune = wave - std::floor(wave);
    return lit(s.base(0xd9bd7c, 0xe8d198, 0.06f), 0.95f + 0.09f * ramp(0, 0.85f, dune) * ramp(1, 0.85f, dune));
}

Rgb badlandsGround(const Spot& s) {
    const std::uint32_t seed = s.seed;
    const float x = s.x, y = s.y;
    const float height = fbm(seed + 21, x / 60, y / 60) * 9;
    const float band = height - std::floor(height);
    static constexpr std::array<std::uint32_t, 4> kStrata = {0xb5683f, 0xc98352, 0x9c5636, 0xd39c69};
    const Rgb strata = rgb(kStrata[static_cast<std::size_t>(std::max(0, floorOf(height))) % kStrata.size()]);
    return lit(strata, 0.84f + 0.22f * ramp(0, 0.3f, band) + s.fine * 0.10f);
}

Rgb tundraGround(const Spot& s) {
    const std::uint32_t seed = s.seed;
    const float x = s.x, y = s.y;
    const float moss = ramp(0.45f, 0.62f, fbm(seed + 22, x / 18, y / 18));
    return lit(mix(rgb(0xa9a58c), rgb(0x8a9474), moss), 0.97f + s.broad * 0.06f + s.fine * 0.14f);
}

Rgb snowGround(const Spot& s) {
    const std::uint32_t seed = s.seed;
    const float x = s.x, y = s.y;
    return lit(s.base(0xdde6ec, 0xf4f7f8, 0.03f), 1 + std::min(0.03f, relief(seed + 23, x / 45, y / 45, 0.3f) * 0.7f));
}

Rgb iceGround(const Spot& s) {
    const std::uint32_t seed = s.seed;
    const float x = s.x, y = s.y;
    const Cells floe = cells(seed + 24, x / 58, y / 58);
    const Rgb ice = lit(mix(rgb(0xbcd9e6), rgb(0xdcedf3), unitOf(floe.id >> 4)), 1 + s.fine * 0.03f);
    return mix(rgb(0x7fb0c8), ice, ramp(0.0f, 0.07f, floe.edge + s.fine * 0.02f));
}

Rgb volcanicGround(const Spot& s) {
    const std::uint32_t seed = s.seed;
    const float x = s.x, y = s.y;
    const float wx = x + 10 * noise(seed + 25, x / 14, y / 14), wy = y + 10 * noise(seed + 26, x / 14, y / 14);
    const Cells crust = cells(seed + 27, wx / 52, wy / 52);
    const float hot = ramp(0.45f, 0.65f, fbm(seed + 28, x / 80, y / 80));
    const Rgb rock = s.base(0x3a3433, 0x524a47, 0.2f);
    const Rgb glow = mix(rgb(0x2a2423), rgb(0xf07a24), hot);
    return mix(glow, mix(mix(rock, rgb(0x8a3a1c), hot * 0.6f), rock, ramp(0.05f, 0.18f, crust.edge)),
               ramp(0.02f, 0.07f, crust.edge));
}

Rgb wastelandGround(const Spot& s) {
    const std::uint32_t seed = s.seed;
    const float x = s.x, y = s.y;
    const float wx = x + 6 * noise(seed + 29, x / 9, y / 9), wy = y + 6 * noise(seed + 30, x / 9, y / 9);
    const Cells crack = cells(seed + 31, wx / 24, wy / 24);
    return lit(s.base(0x8b7c69, 0xa39380, 0.12f), 0.72f + 0.28f * ramp(0.0f, 0.08f, crack.edge));
}

// The painted ground at a pixel.
Rgb paintedGround(Ground ground, std::uint32_t seed, float x, float y, float amount) {
    const Spot s{seed, x, y, amount, fbm(seed + 11, x / 90, y / 90), noise(seed + 12, x / 3.1f, y / 3.1f) - 0.5f};
    switch (ground) {
    case Ground::Grass: return grassGround(s);
    case Ground::Forest: return s.base(0x55702f, 0x68853c, 0.16f);
    case Ground::PineForest: return s.base(0x4c6634, 0x5d773f, 0.16f);
    case Ground::MixedWoods: return s.base(0x506b32, 0x627e3d, 0.16f);
    case Ground::Jungle: return s.base(0x456b2f, 0x568038, 0.18f);
    case Ground::Savanna: return savannaGround(s);
    case Ground::Farmland: return farmlandGround(s);
    case Ground::Swamp: return swampGround(s);
    case Ground::Hills:
        return lit(s.base(0x7f9049, 0x9aa75a, 0.10f), 1 + relief(seed + 18, x / 40, y / 40, 0.25f) * 0.6f);
    case Ground::Rock:
        return lit(s.base(0x81795f, 0x9c9276, 0.14f), 1 + relief(seed + 19, x / 26, y / 26, 0.25f) * 0.9f);
    case Ground::Desert: return desertGround(s);
    case Ground::Badlands: return badlandsGround(s);
    case Ground::Tundra: return tundraGround(s);
    case Ground::Snow: return snowGround(s);
    case Ground::Ice: return iceGround(s);
    case Ground::Volcanic: return volcanicGround(s);
    case Ground::Wasteland: return wastelandGround(s);
    }
    return {};
}

constexpr std::uint32_t kInk = 0x3b2b1c;

// The parchment at a pixel, and what of a terrain is drawn as a texture instead of little pictures (0..1 ink).
Rgb parchment(std::uint32_t seed, float x, float y) {
    const float stain = fbm(seed + 41, x / 210, y / 210), grain = noise(seed + 42, x / 2.3f, y / 2.3f) - 0.5f;
    return lit(mix(rgb(0xdcc59a), rgb(0xf0dfb9), ramp(0.2f, 0.7f, stain)), 1 + grain * 0.045f);
}
Rgb inkTint(Ground ground) {
    static constexpr std::array<std::uint32_t, kGroundCount> kTints = {
        0xc9cf95, 0xa9b780, 0x93b07c, 0xe0c983, 0xdccb86, 0xa9ab83, 0xcfc48f, 0xbfb29a, 0xf0d79c,
        0xdca67c, 0xcfcdb4, 0xf6f1e4, 0xd5e2e2, 0xa8948a, 0xc4b196, 0xa1b282, 0xa5b481};
    return rgb(kTints[static_cast<std::size_t>(ground)]);
}
float inkTexture(Ground ground, std::uint32_t seed, float x, float y) {
    if (ground == Ground::Farmland) {
        const Cells field = fieldAt(PaintLook::Ink, seed, x, y);
        const float turn = unitOf(field.id >> 8) * 3.14159f;
        const float at = (x * std::cos(turn) + y * std::sin(turn)) / 7;
        const float row = std::abs(at - std::floor(at) - 0.5f) * 7;
        return std::max(0.75f * (1 - ramp(0.02f, 0.05f, field.edge)), 0.35f * (1 - ramp(0.3f, 1.1f, row)));
    }
    if (ground == Ground::Ice) return 0.5f * (1 - ramp(0.008f, 0.03f, cells(seed + 24, x / 70, y / 70).edge));
    if (ground == Ground::Wasteland) {
        const float wx = x + 6 * noise(seed + 29, x / 9, y / 9), wy = y + 6 * noise(seed + 30, x / 9, y / 9);
        return 0.55f * (1 - ramp(0.02f, 0.07f, cells(seed + 31, wx / 30, wy / 30).edge));
    }
    return 0;
}

// A piece of the map being drawn: the distance to the coast around it, and what covers each spot.
class Piece {
public:
    Piece(const WorldPaint& m, const PaintRect& r) : m_(m), r_(r) {
        // The data around the piece, as far as anything drawn on it can come from.
        c0_ = r.x / kPaintCell - kPad;
        r0_ = r.y / kPaintCell - kPad;
        w_ = (r.w + kPaintCell - 1) / kPaintCell + 2 * kPad + 2;
        h_ = (r.h + kPaintCell - 1) / kPaintCell + 2 * kPad + 2;
        measureCoast();
        for (int g = 0; g < kGroundCount; ++g)
            if (!m.covers[static_cast<std::size_t>(g)].empty() && covered(g)) {
                here_.push_back(g);
                spread(g);
            }
    }

    Canvas draw() {
        Canvas out(r_.w, r_.h);
        for (int y = 0; y < r_.h; ++y)
            for (int x = 0; x < r_.w; ++x) {
                const Rgb c = pixel(static_cast<float>(r_.x + x) + 0.5f, static_cast<float>(r_.y + y) + 0.5f);
                std::uint8_t* p = &out.px[(static_cast<std::size_t>(y) * static_cast<std::size_t>(r_.w) +
                                           static_cast<std::size_t>(x)) *
                                          4];
                p[0] = static_cast<std::uint8_t>(std::clamp(c.r + 0.5f, 0.0f, 255.0f));
                p[1] = static_cast<std::uint8_t>(std::clamp(c.g + 0.5f, 0.0f, 255.0f));
                p[2] = static_cast<std::uint8_t>(std::clamp(c.b + 0.5f, 0.0f, 255.0f));
            }
        drawMarks(out);
        return out;
    }

private:
    static constexpr int kPad = 46;       // cells
    static constexpr int kSpread = 8;     // cells, three times over
    static constexpr int kMarkReach = 48; // pixels a little picture can reach from its middle

    // The data at a spot in cells, smoothly between its values.
    static float sample(const std::vector<std::uint8_t>& data, int cols, int rows, float cx, float cy) {
        cx = std::clamp(cx - 0.5f, 0.0f, static_cast<float>(cols - 1));
        cy = std::clamp(cy - 0.5f, 0.0f, static_cast<float>(rows - 1));
        const int x = static_cast<int>(cx), y = static_cast<int>(cy);
        const int x1 = std::min(x + 1, cols - 1), y1 = std::min(y + 1, rows - 1);
        const float fx = cx - static_cast<float>(x), fy = cy - static_cast<float>(y);
        const auto v = [&](int a, int b) {
            return static_cast<float>(
                data[static_cast<std::size_t>(b) * static_cast<std::size_t>(cols) + static_cast<std::size_t>(a)]);
        };
        const float top = v(x, y) + (v(x1, y) - v(x, y)) * fx, bottom = v(x, y1) + (v(x1, y1) - v(x, y1)) * fx;
        return top + (bottom - top) * fy;
    }

    bool covered(int g) const {
        const auto& data = m_.covers[static_cast<std::size_t>(g)];
        for (int y = std::max(0, r0_); y < std::min(m_.rows, r0_ + h_); ++y)
            for (int x = std::max(0, c0_); x < std::min(m_.cols, c0_ + w_); ++x)
                if (data[static_cast<std::size_t>(y) * static_cast<std::size_t>(m_.cols) + static_cast<std::size_t>(x)])
                    return true;
        return false;
    }

    // Data around the piece, averaged over `reach` cells three times, which is close to a bell curve. Whole numbers
    // until the end, so that every piece gets exactly the same.
    std::vector<float> averaged(std::vector<std::uint64_t> v, int reach) const {
        const auto W = static_cast<std::size_t>(w_), H = static_cast<std::size_t>(h_);
        std::vector<std::uint64_t> line;
        const auto average = [&](std::size_t start, std::size_t step, std::size_t count) {
            line.resize(count);
            for (std::size_t i = 0; i < count; ++i) line[i] = v[start + i * step];
            const int n = static_cast<int>(count);
            const auto at = [&](int i) { return line[static_cast<std::size_t>(std::clamp(i, 0, n - 1))]; };
            std::uint64_t sum = 0;
            for (int i = -reach; i <= reach; ++i) sum += at(i);
            for (int i = 0; i < n; ++i) {
                v[start + static_cast<std::size_t>(i) * step] = sum;
                sum += at(i + reach + 1) - at(i - reach);
            }
        };
        float scale = 1 / 255.0f;
        for (int pass = 0; pass < 3 && reach > 0; ++pass) {
            for (std::size_t y = 0; y < H; ++y) average(y * W, 1, W);
            for (std::size_t x = 0; x < W; ++x) average(x, W, H);
            scale /= static_cast<float>((2 * reach + 1) * (2 * reach + 1));
        }
        std::vector<float> out(v.size());
        for (std::size_t i = 0; i < v.size(); ++i) out[i] = static_cast<float>(v[i]) * scale;
        return out;
    }

    // A terrain's cover around the piece, spread out so it fades into its neighbours whatever brush laid it.
    void spread(int g) {
        const auto& data = m_.covers[static_cast<std::size_t>(g)];
        std::vector<std::uint64_t> v;
        v.reserve(static_cast<std::size_t>(w_) * static_cast<std::size_t>(h_));
        for (int y = 0; y < h_; ++y)
            for (int x = 0; x < w_; ++x) {
                const int c = std::clamp(c0_ + x, 0, m_.cols - 1), r = std::clamp(r0_ + y, 0, m_.rows - 1);
                v.push_back(data[static_cast<std::size_t>(r) * static_cast<std::size_t>(m_.cols) +
                                 static_cast<std::size_t>(c)]);
            }
        const int reach = static_cast<int>(std::lround(std::clamp(m_.blend, 0.0, 1.0) * kSpread));
        auto& out = near_[static_cast<std::size_t>(g)];
        out = averaged(v, reach);
        if (reach == 0) return;
        // A small patch would fade away altogether, so its middle gets most of what it lost back.
        const std::vector<float> close = averaged(std::move(v), (reach + 2) / 3);
        for (std::size_t i = 0; i < out.size(); ++i) out[i] += close[i] * (close[i] - out[i]) * 0.4f;
    }

    // Squared distances along one line (Felzenszwalb and Huttenlocher), in cells.
    static void distanceLine(std::vector<float>& f, std::vector<float>& d, std::vector<int>& v, std::vector<float>& z) {
        const int n = static_cast<int>(f.size());
        int k = 0;
        const auto at = [](const std::vector<float>& a, int i) { return a[static_cast<std::size_t>(i)]; };
        v[0] = 0;
        z[0] = -1e9f;
        z[1] = 1e9f;
        const auto meet = [&](int q, int p) {
            return ((at(f, q) + static_cast<float>(q * q)) - (at(f, p) + static_cast<float>(p * p))) /
                   static_cast<float>(2 * q - 2 * p);
        };
        for (int q = 1; q < n; ++q) {
            float s = meet(q, v[static_cast<std::size_t>(k)]);
            while (k > 0 && s <= z[static_cast<std::size_t>(k)]) s = meet(q, v[static_cast<std::size_t>(--k)]);
            ++k;
            v[static_cast<std::size_t>(k)] = q;
            z[static_cast<std::size_t>(k)] = s;
            z[static_cast<std::size_t>(k) + 1] = 1e9f;
        }
        k = 0;
        for (int q = 0; q < n; ++q) {
            while (z[static_cast<std::size_t>(k) + 1] < static_cast<float>(q)) ++k;
            const int p = v[static_cast<std::size_t>(k)];
            d[static_cast<std::size_t>(q)] = static_cast<float>((q - p) * (q - p)) + at(f, p);
        }
    }

    std::vector<float> distances(const std::vector<std::uint8_t>& land, std::uint8_t to) const {
        const auto W = static_cast<std::size_t>(w_), H = static_cast<std::size_t>(h_);
        std::vector<float> out(W * H);
        for (std::size_t i = 0; i < out.size(); ++i) out[i] = land[i] == to ? 0.0f : 1e6f;
        std::vector<float> f, d;
        std::vector<int> v;
        std::vector<float> z;
        const auto size = [&](std::size_t n) {
            f.resize(n);
            d.resize(n);
            v.resize(n);
            z.resize(n + 1);
        };
        size(H);
        for (std::size_t x = 0; x < W; ++x) {
            for (std::size_t y = 0; y < H; ++y) f[y] = out[y * W + x];
            distanceLine(f, d, v, z);
            for (std::size_t y = 0; y < H; ++y) out[y * W + x] = d[y];
        }
        size(W);
        for (std::size_t y = 0; y < H; ++y) {
            std::copy_n(out.begin() + static_cast<std::ptrdiff_t>(y * W), W, f.begin());
            distanceLine(f, d, v, z);
            for (std::size_t x = 0; x < W; ++x) out[y * W + x] = std::sqrt(d[x]);
        }
        return out;
    }

    // How far each cell is from the coast, in pixels: over 0 on land.
    void measureCoast() {
        const auto W = static_cast<std::size_t>(w_), H = static_cast<std::size_t>(h_);
        std::vector<std::uint8_t> land(W * H);
        const float reach = static_cast<float>(m_.rough) * 44;
        for (int y = 0; y < h_; ++y)
            for (int x = 0; x < w_; ++x) {
                const float cx = static_cast<float>(c0_ + x) + 0.5f, cy = static_cast<float>(r0_ + y) + 0.5f;
                float wx = 0, wy = 0;
                if (reach > 0) {
                    wx = (fbm(m_.seed + 51, cx / 22, cy / 22) - 0.5f) * reach +
                         (noise(m_.seed + 55, cx / 4, cy / 4) - 0.5f) * reach * 0.3f;
                    wy = (fbm(m_.seed + 61, cx / 22, cy / 22) - 0.5f) * reach +
                         (noise(m_.seed + 65, cx / 4, cy / 4) - 0.5f) * reach * 0.3f;
                }
                land[static_cast<std::size_t>(y) * W + static_cast<std::size_t>(x)] =
                    sample(m_.land, m_.cols, m_.rows, cx + wx, cy + wy) >= 128;
            }
        const std::vector<float> toSea = distances(land, 0), toLand = distances(land, 1);
        std::vector<float> raw(W * H);
        for (std::size_t i = 0; i < raw.size(); ++i)
            raw[i] = std::clamp(land[i] ? toSea[i] - 0.5f : 0.5f - toLand[i], -20.0f, 20.0f) * kCell;
        coast_ = raw; // smoothed, so the coast isn't made of little squares
        for (std::size_t y = 1; y + 1 < H; ++y)
            for (std::size_t x = 1; x + 1 < W; ++x) {
                const std::size_t i = y * W + x;
                coast_[i] = (raw[i] * 4 + (raw[i - 1] + raw[i + 1] + raw[i - W] + raw[i + W]) * 2 + raw[i - W - 1] +
                             raw[i - W + 1] + raw[i + W - 1] + raw[i + W + 1]) /
                            16;
            }
    }

    float coastAt(float x, float y) const { return around(coast_, x, y); }

    // A value of the cells around the piece at a pixel, smoothly between them.
    // Which cell and how far into it come from the place on the map, not in the piece, or rounding would differ
    // between pieces.
    float around(const std::vector<float>& v, float x, float y) const {
        const float cx = x / kCell - 0.5f, cy = y / kCell - 0.5f;
        const int ix = floorOf(cx), iy = floorOf(cy);
        const float fx = cx - static_cast<float>(ix), fy = cy - static_cast<float>(iy);
        const auto W = static_cast<std::size_t>(w_);
        const std::size_t i = static_cast<std::size_t>(iy - r0_) * W + static_cast<std::size_t>(ix - c0_);
        const float top = v[i] + (v[i + 1] - v[i]) * fx, bottom = v[i + W] + (v[i + W + 1] - v[i + W]) * fx;
        return top + (bottom - top) * fy;
    }

    // How painted terrains give way at a border, when fading alone won't do. Each gets its smooth amount there (0..1)
    // and the weight it would have, and returns the weight to use: the highest weights at a place are what shows.
    float grassBorder(float /*amount*/, float w, float /*x*/, float /*y*/) const { return w; }
    float savannaBorder(float /*amount*/, float w, float /*x*/, float /*y*/) const { return w; }
    float farmlandBorder(float amount, float w, float x, float y) const { // field by field
        if (amount >= 0.99f) return w;
        const auto blend = static_cast<float>(std::clamp(m_.blend, 0.0, 1.0));
        return w + (unitOf(fieldAt(m_.look, m_.seed, x, y).id >> 3) - 0.5f) * 0.7f * blend;
    }
    float swampBorder(float /*amount*/, float w, float /*x*/, float /*y*/) const { return w; }
    float desertBorder(float /*amount*/, float w, float /*x*/, float /*y*/) const { return w; }
    float badlandsBorder(float /*amount*/, float w, float /*x*/, float /*y*/) const { return w; }
    float tundraBorder(float /*amount*/, float w, float /*x*/, float /*y*/) const { return w; }
    float snowBorder(float /*amount*/, float w, float /*x*/, float /*y*/) const { return w; }
    float iceBorder(float /*amount*/, float w, float /*x*/, float /*y*/) const { return w; }
    float volcanicBorder(float /*amount*/, float w, float /*x*/, float /*y*/) const { return w; }
    float wastelandBorder(float /*amount*/, float w, float /*x*/, float /*y*/) const { return w; }
    float ownBorder(Ground ground, float amount, float w, float x, float y) const {
        switch (ground) {
        case Ground::Grass: return grassBorder(amount, w, x, y);
        case Ground::Savanna: return savannaBorder(amount, w, x, y);
        case Ground::Farmland: return farmlandBorder(amount, w, x, y);
        case Ground::Swamp: return swampBorder(amount, w, x, y);
        case Ground::Desert: return desertBorder(amount, w, x, y);
        case Ground::Badlands: return badlandsBorder(amount, w, x, y);
        case Ground::Tundra: return tundraBorder(amount, w, x, y);
        case Ground::Snow: return snowBorder(amount, w, x, y);
        case Ground::Ice: return iceBorder(amount, w, x, y);
        case Ground::Volcanic: return volcanicBorder(amount, w, x, y);
        case Ground::Wasteland: return wastelandBorder(amount, w, x, y);
        default: return w;
        }
    }

    // How much of each terrain is at a spot. Borders wander a little, so a brush's edge doesn't show.
    using Weights = std::array<float, kGroundCount>;
    // `plain` is without that: a smooth fade, for how thick trees and rocks stand.
    void weightsAt(float x, float y, Weights& out, Weights& plain) const {
        plain.fill(0);
        const float wx = x + (fbm(m_.seed + 71, x / 46, y / 46) - 0.5f) * 44,
                    wy = y + (fbm(m_.seed + 81, x / 46, y / 46) - 0.5f) * 44;
        float all = 0;
        for (const int g : here_) {
            const auto i = static_cast<std::size_t>(g);
            if (g != 0) all += plain[i] = around(near_[i], wx, wy);
        }
        plain[0] = std::max(0.0f, 1 - all);
        const auto blend = static_cast<float>(std::clamp(m_.blend, 0.0, 1.0));
        const float band = 0.16f + 0.7f * blend;
        float best = 0;
        for (std::size_t i = 0; i < out.size(); ++i) {
            if (plain[i] <= 0.01f) {
                out[i] = 0;
                continue;
            }
            // Broad and fine patches of one reach into the other before it gives way.
            const auto salt = static_cast<std::uint32_t>(i);
            float w = plain[i] + (noise(m_.seed + 91 + salt, x / 7, y / 7) - 0.5f) * 0.25f;
            if (blend > 0) w += (noise(m_.seed + 121 + salt, x / 24, y / 24) - 0.5f) * 0.4f * blend;
            if (m_.look == PaintLook::Painted)
                w = ownBorder(static_cast<Ground>(i), plain[i], w, x, y);
            else if (i == static_cast<std::size_t>(Ground::Farmland) && plain[i] < 0.99f) // field by field
                w += (unitOf(fieldAt(m_.look, m_.seed, x, y).id >> 3) - 0.5f) * 0.7f * blend;
            out[i] = std::max(0.001f, w);
            best = std::max(best, out[i]);
        }
        float sum = 0;
        for (auto& w : out) {
            w = w > 0 ? std::max(0.0f, w - best + band) : 0;
            sum += w *= w;
        }
        for (auto& w : out) w /= sum;
    }

    Rgb pixel(float x, float y) const {
        const bool ink = m_.look == PaintLook::Ink;
        const float shore = coastAt(x, y) + (noise(m_.seed + 95, x / 6, y / 6) - 0.5f) * 5 *
                                                static_cast<float>(std::min(1.0, m_.rough * 2));
        Rgb out;
        if (shore < 1) out = sea(x, y, shore);
        if (shore > -1) {
            const float k = std::clamp(shore + 0.5f, 0.0f, 1.0f);
            const Rgb ground = land(x, y, shore);
            out = shore < 1 ? mix(out, ground, k) : ground;
        }
        // The shoreline itself.
        const float line = ink ? 1.7f : 1.4f;
        const float dark = std::clamp(line + 0.5f - std::abs(shore), 0.0f, 1.0f);
        return mix(out, ink ? rgb(kInk) : rgb(0x3a3c2c), dark * (ink ? 0.92f : 0.7f));
    }

    Rgb land(float x, float y, float shore) const {
        Weights w;
        Weights plain;
        weightsAt(x, y, w, plain);
        Rgb out;
        float drawn = 0;
        if (m_.look == PaintLook::Ink) {
            for (std::size_t i = 0; i < w.size(); ++i) {
                if (w[i] <= 0) continue;
                const Rgb tint = inkTint(static_cast<Ground>(i));
                out = {out.r + tint.r * w[i], out.g + tint.g * w[i], out.b + tint.b * w[i]};
                drawn += inkTexture(static_cast<Ground>(i), m_.seed, x, y) * w[i];
            }
            return mix(mix(parchment(m_.seed, x, y), out, 0.42f), rgb(kInk), drawn);
        }
        for (std::size_t i = 0; i < w.size(); ++i) {
            if (w[i] <= 0) continue;
            const Rgb c = paintedGround(static_cast<Ground>(i), m_.seed, x, y, plain[i]);
            out = {out.r + c.r * w[i], out.g + c.g * w[i], out.b + c.b * w[i]};
        }
        const float cold = w[static_cast<std::size_t>(Ground::Snow)] + w[static_cast<std::size_t>(Ground::Ice)];
        return mix(out, rgb(0xdcc794), (1 - ramp(3, 10, shore)) * 0.7f * (1 - std::min(1.0f, cold))); // a thin beach
    }

    Rgb sea(float x, float y, float shore) const {
        const float out = -shore; // pixels from the coast
        const bool ink = m_.look == PaintLook::Ink;
        const float swell = fbm(m_.seed + 96, x / 130, y / 90);
        Rgb c =
            ink ? mix(parchment(m_.seed, x, y), rgb(0x9fb3ab), 0.42f + swell * 0.12f)
                : lit(mix(rgb(0x2a5674), rgb(0x34688a), swell), 1 + (noise(m_.seed + 97, x / 9, y / 3) - 0.5f) * 0.03f);
        if (m_.coast == CoastStyle::Glow) {
            const float glow = std::exp(-out / (ink ? 22.0f : 26.0f));
            c = ink ? mix(c, rgb(0x6f847c), glow * 0.7f) : mix(c, rgb(0x7fc4c4), glow * 0.85f);
        } else if (m_.coast == CoastStyle::Ripples) {
            const float wander = (noise(m_.seed + 98, x / 24, y / 24) - 0.5f) * 3;
            float line = 0, at = 8, gap = 9;
            for (int i = 0; i < 4; ++i) {
                const float d = std::abs(out + wander - at);
                line = std::max(line, std::clamp(1.4f - d, 0.0f, 1.0f) * (0.85f - 0.18f * static_cast<float>(i)));
                at += gap;
                gap += 3;
            }
            if (!ink) c = mix(c, rgb(0x4f8fa6), std::exp(-out / 34) * 0.6f);
            c = mix(c, ink ? rgb(kInk) : rgb(0xc4e4e6), line * (ink ? 0.8f : 0.7f));
        }
        return c;
    }

    // ---- Little pictures: trees, hills, tufts ------------------------------------------------------

    struct Mark {
        float x, y;
        Ground ground;
        std::uint32_t h;
        float size; // 1 for its full size
    };
    static bool isWoods(Ground g) {
        return g == Ground::Forest || g == Ground::PineForest || g == Ground::MixedWoods || g == Ground::Jungle;
    }
    // More chances from one spot's number, each its own.
    static float rollOf(std::uint32_t h, int which) { return unitOf(hashOf(h, which, 77)); }
    // How far apart a terrain's little pictures are, and how many of the spots have one.
    static std::pair<float, float> spacing(Ground ground, bool ink) {
        switch (ground) {
        case Ground::Grass: return ink ? std::pair{58.0f, 0.55f} : std::pair{26.0f, 0.5f};
        case Ground::Forest: return ink ? std::pair{21.0f, 1.0f} : std::pair{13.0f, 1.0f};
        case Ground::PineForest: return ink ? std::pair{15.0f, 1.0f} : std::pair{13.0f, 1.0f};
        case Ground::MixedWoods: return ink ? std::pair{17.0f, 1.0f} : std::pair{13.0f, 1.0f};
        case Ground::Jungle: return ink ? std::pair{17.0f, 1.0f} : std::pair{12.0f, 1.0f};
        case Ground::Savanna: return ink ? std::pair{44.0f, 0.75f} : std::pair{38.0f, 0.6f};
        case Ground::Swamp: return ink ? std::pair{30.0f, 0.8f} : std::pair{20.0f, 0.6f};
        case Ground::Hills: return ink ? std::pair{36.0f, 0.9f} : std::pair{29.0f, 0.95f};
        case Ground::Rock: return ink ? std::pair{30.0f, 0.95f} : std::pair{24.0f, 0.95f};
        case Ground::Desert: return ink ? std::pair{15.0f, 0.9f} : std::pair{0.0f, 0.0f};
        case Ground::Badlands: return ink ? std::pair{44.0f, 0.85f} : std::pair{0.0f, 0.0f};
        case Ground::Tundra: return ink ? std::pair{24.0f, 0.75f} : std::pair{18.0f, 0.5f};
        case Ground::Snow: return ink ? std::pair{38.0f, 0.6f} : std::pair{0.0f, 0.0f};
        case Ground::Volcanic: return ink ? std::pair{46.0f, 0.85f} : std::pair{0.0f, 0.0f};
        case Ground::Wasteland: return ink ? std::pair{0.0f, 0.0f} : std::pair{30.0f, 0.45f};
        default: return {0.0f, 0.0f};
        }
    }

    void drawMarks(Canvas& out) const {
        const bool ink = m_.look == PaintLook::Ink;
        std::vector<Mark> marks;
        std::vector<int> grounds = here_;
        if (std::find(grounds.begin(), grounds.end(), 0) == grounds.end()) grounds.push_back(0);
        for (const int g : grounds) {
            const auto ground = static_cast<Ground>(g);
            const auto [gap, chance] = spacing(ground, ink);
            if (gap <= 0) continue;
            const auto cell = [gap = gap](int v) { return floorOf(static_cast<float>(v) / gap); };
            for (int j = cell(r_.y - kMarkReach) - 1; j <= cell(r_.y + r_.h + kMarkReach); ++j)
                for (int i = cell(r_.x - kMarkReach) - 1; i <= cell(r_.x + r_.w + kMarkReach); ++i) {
                    const std::uint32_t h = hashOf(m_.seed + 200 + static_cast<std::uint32_t>(g), i, j);
                    if (unitOf(h * 2654435761u >> 8) >= chance) continue;
                    // Every second row is moved over by half, so they don't line up. Painted woods stand anyhow.
                    const bool wide = !ink && (ground == Ground::Rock || ground == Ground::Hills);
                    const bool woods = !ink && isWoods(ground);
                    const float loose = woods || wide ? 1.0f : 0.6f, from = (1 - loose) / 2;
                    const float x = (static_cast<float>(i) + from + loose * unitOf(h) + (j & 1 ? 0.5f : 0.0f)) * gap;
                    const float y = (static_cast<float>(j) + from + loose * unitOf(h >> 16)) * gap;
                    if (woods && fbm(m_.seed + 131, x / 30, y / 30) < 0.22f + 0.09f * rollOf(h, 9)) continue; // a glade
                    if (x < static_cast<float>(r_.x - kMarkReach) || x > static_cast<float>(r_.x + r_.w + kMarkReach) ||
                        y < static_cast<float>(r_.y - kMarkReach) || y > static_cast<float>(r_.y + r_.h + kMarkReach))
                        continue;
                    if (x < 0 || y < 0 || x >= static_cast<float>(m_.width) || y >= static_cast<float>(m_.height))
                        continue;
                    if (coastAt(x, y) < (wide ? 22.0f : gap > 24 ? 14.0f : 9.0f)) continue;
                    Weights w;
                    Weights plain;
                    weightsAt(x, y, w, plain);
                    // Toward a border they get fewer and smaller.
                    const float thick = plain[static_cast<std::size_t>(g)];
                    const float some = static_cast<float>(std::clamp(m_.blend, 0.0, 1.0)) * 0.42f;
                    if (thick < 0.5f + (unitOf(h * 48271u >> 7) - 0.5f) * 2 * some) continue;
                    marks.push_back({x, y, ground, h, 0.6f + 0.4f * ramp(0.1f, 0.75f, thick)});
                }
        }
        std::sort(marks.begin(), marks.end(), [](const Mark& a, const Mark& b) { // the nearer ones over the farther
            return a.y != b.y ? a.y < b.y : a.x != b.x ? a.x < b.x : a.ground < b.ground;
        });
        for (const auto& k : marks)
            if (ink)
                inkMark(out, k);
            else
                paintedMark(out, k);
    }

    // Shapes, given on the map.
    void shape(Canvas& c, float x0, float y0, float x1, float y1, std::uint32_t color,
               const std::function<float(float, float)>& cover) const {
        const int ax = std::max(r_.x, floorOf(x0)), bx = std::min(r_.x + r_.w, floorOf(x1) + 1);
        const int ay = std::max(r_.y, floorOf(y0)), by = std::min(r_.y + r_.h, floorOf(y1) + 1);
        for (int y = ay; y < by; ++y)
            for (int x = ax; x < bx; ++x) {
                const float a = cover(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f);
                if (a > 0) c.blend(x - r_.x, y - r_.y, color, a);
            }
    }
    void line(Canvas& c, float x0, float y0, float x1, float y1, float width, std::uint32_t color, float a) const {
        const float dx = x1 - x0, dy = y1 - y0, len = std::max(0.0001f, dx * dx + dy * dy), r = width / 2 + 1;
        shape(c, std::min(x0, x1) - r, std::min(y0, y1) - r, std::max(x0, x1) + r, std::max(y0, y1) + r, color,
              [&](float x, float y) {
                  const float t = std::clamp(((x - x0) * dx + (y - y0) * dy) / len, 0.0f, 1.0f);
                  const float ex = x - x0 - dx * t, ey = y - y0 - dy * t;
                  return a * std::clamp(width / 2 + 0.5f - std::sqrt(ex * ex + ey * ey), 0.0f, 1.0f);
              });
    }
    // `soft`: fades from the middle.
    void oval(Canvas& c, float cx, float cy, float rx, float ry, std::uint32_t color, float a,
              bool soft = false) const {
        shape(c, cx - rx - 1, cy - ry - 1, cx + rx + 1, cy + ry + 1, color, [&](float x, float y) {
            const float ex = (x - cx) / rx, ey = (y - cy) / ry, d = std::sqrt(ex * ex + ey * ey);
            return soft ? a * ramp(1, 0, d) : a * std::clamp((1 - d) * std::min(rx, ry) + 0.5f, 0.0f, 1.0f);
        });
    }
    // The part of a triangle's height from its foot at y to its top.
    void triangle(Canvas& c, float x0, float x1, float topX, float topY, float foot, std::uint32_t color,
                  float a) const {
        shape(c, std::min(x0, topX) - 1, topY - 1, std::max(x1, topX) + 1, foot + 1, color, [&](float x, float y) {
            const float t = (y - topY) / (foot - topY);
            if (t < 0 || t > 1) return 0.0f;
            const float l = topX + (x0 - topX) * t, r = topX + (x1 - topX) * t;
            return a * std::clamp(std::min(x - l, r - x) + 0.5f, 0.0f, 1.0f);
        });
    }

    // Each pixel of a shape with its own shade of one color: `look` gives how much it covers and how light it is.
    void shaded(Canvas& c, float x0, float y0, float x1, float y1, std::uint32_t color,
                const std::function<std::pair<float, float>(float, float)>& look) const {
        const int ax = std::max(r_.x, floorOf(x0)), bx = std::min(r_.x + r_.w, floorOf(x1) + 1);
        const int ay = std::max(r_.y, floorOf(y0)), by = std::min(r_.y + r_.h, floorOf(y1) + 1);
        for (int y = ay; y < by; ++y)
            for (int x = ax; x < bx; ++x) {
                const auto [a, light] = look(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f);
                if (a > 0) c.blend(x - r_.x, y - r_.y, shade(color, std::clamp(light, 0.28f, 1.5f)), a);
            }
    }

    // How painted trees are drawn: standing up, seen from the side, with a thin dark edge around each shape, lit from
    // the top left. They stand on (x, y).
    static constexpr float kEdgeLight = 0.36f;
    void footShadow(Canvas& c, float x, float y, float w) const {
        oval(c, x + w * 0.55f, y + 0.4f, w * 1.25f, std::max(1.8f, w * 0.38f), 0x1c2410, 0.5f, true);
    }
    void trunk(Canvas& c, float x, float y, float height, float width) const {
        line(c, x, y, x, y - height, width + 1.5f, 0x2c2114, 0.95f);
        line(c, x - 0.3f, y - 0.3f, x - 0.3f, y - height, width, 0x7a5c3a, 1);
    }

    // A mass of leaves around (x, y). `egg`: how much narrower its top is. `ragged`: how uneven its edge.
    void foliage(Canvas& c, float x, float y, float rx, float ry, std::uint32_t leaf, std::uint32_t h, float ragged,
                 float egg = 0) const {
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

    // The greens stay close together, so a wood reads as one; what differs is the trees' shapes and sizes.
    std::uint32_t leafOf(const Mark& k, std::uint32_t dark, std::uint32_t light, std::uint32_t rare) const {
        const float patch = fbm(m_.seed + 38, k.x / 80, k.y / 80) + (rollOf(k.h, 4) - 0.5f) * 0.5f;
        Rgb tone = mix(rgb(dark), rgb(light), ramp(0.2f, 0.85f, patch));
        if (rollOf(k.h, 5) < 0.05f) tone = mix(tone, rgb(rare), 0.35f);
        return packed(lit(tone, 0.92f + 0.16f * rollOf(k.h, 6)));
    }

    void bush(Canvas& c, float x, float y, float w, std::uint32_t leaf, std::uint32_t h) const {
        footShadow(c, x, y, w);
        foliage(c, x, y - w * 0.55f, w, w * 0.68f, leaf, h, 0.35f);
    }

    void leafyTree(Canvas& c, const Mark& k) const {
        const float a = rollOf(k.h, 2), b = rollOf(k.h, 3), x = k.x, y = k.y, s = k.size;
        const std::uint32_t leaf = leafOf(k, 0x4d6a2d, 0x768636, 0xa98f3c);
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
            foliage(c, x + lean * r0 * 0.85f, top + r0 * 0.15f, r0 * 0.95f, r0 * 0.76f, shade(leaf, 0.93), k.h + 1,
                    0.32f);
            foliage(c, x - lean * r0 * 0.9f, top + r0 * 0.3f, r0 * 0.85f, r0 * 0.7f, shade(leaf, 0.97), k.h + 2, 0.32f);
            foliage(c, x - lean * r0 * 0.1f, top - r0 * 0.4f, r0 * 1.05f, r0 * 0.88f, shade(leaf, 1.05), k.h + 3,
                    0.32f);
        } else { // slender
            const float rx = (3.6f + 1.0f * a) * s, ry = (9.0f + 2.8f * b) * s, stem = 2.6f * s;
            footShadow(c, x, y, rx);
            trunk(c, x, y, stem + 2, 1.5f);
            foliage(c, x, y - stem - ry * 0.9f, rx, ry, shade(leaf, 0.93), k.h, 0.2f, 0.6f);
        }
    }

    // A conifer: hanging boughs in tiers that widen to the foot.
    void conifer(Canvas& c, const Mark& k) const {
        const float kind = rollOf(k.h, 1), a = rollOf(k.h, 2), b = rollOf(k.h, 3), x = k.x, y = k.y;
        const std::uint32_t leaf = leafOf(k, 0x3f5b30, 0x5f7239, 0x5b7f74);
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
            return std::pair{std::min({half - std::abs(dx), (py - top) * 0.6f, foot + 1.6f - 1.4f * (1 - out) - py}),
                             tier};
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

    // A palm: a bent trunk with drooping fronds.
    void palm(Canvas& c, const Mark& k, std::uint32_t leaf) const {
        const float a = rollOf(k.h, 2), b = rollOf(k.h, 3), h = (13 + 7 * a) * k.size, r = (7.5f + 2.5f * b) * k.size;
        const float bend = (b - 0.5f) * 6, x = k.x, y = k.y, tx = x + bend, ty = y - h;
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

    // Rainforest: tall crowns close together, palms and undergrowth between.
    void jungleTree(Canvas& c, const Mark& k) const {
        const float kind = rollOf(k.h, 1), a = rollOf(k.h, 2), b = rollOf(k.h, 3), x = k.x, y = k.y, s = k.size;
        const std::uint32_t leaf = leafOf(k, 0x35682f, 0x6a8f34, 0xb0a83e);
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

    // The savanna's tree: a flat top on a forked stem.
    void flatTree(Canvas& c, const Mark& k) const {
        const float a = rollOf(k.h, 2), b = rollOf(k.h, 3), w = (8.5f + 4 * a) * k.size, h = (9 + 4 * b) * k.size;
        const float x = k.x, y = k.y;
        const std::uint32_t leaf = leafOf(k, 0x6b7a33, 0x8f9440, 0xb0913c);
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

    // A mountain: one to three peaks, ridges running down from the highest, its left side lit and its foot lost in the
    // ground.
    void mountain(Canvas& c, const Mark& k) const {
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

    // A hill: a low round back or two, grass on it, with a few strokes down its shaded side.
    void hill(Canvas& c, const Mark& k) const {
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

    // Groves of one and of the other, with some of each among them.
    bool isConifer(const Mark& k, float stray) const {
        if (k.ground != Ground::MixedWoods) return k.ground == Ground::PineForest;
        return fbm(m_.seed + 39, k.x / 40, k.y / 40) + stray > 0.5f;
    }

    void grassMark(Canvas& c, const Mark& k) const {
        const float u = unitOf(k.h * 40503u >> 4);
        const float v = unitOf(k.h * 69069u >> 9);
        const float x = k.x;
        const float y = k.y;

        for (int i = -1; i <= 1; ++i)
            line(c, x + static_cast<float>(i) * 1.6f, y, x + static_cast<float>(i) * 2.6f, y - 3 - u * 2, 1,
                 v < 0.5f ? 0x587636 : 0xa7c06c, 0.45f);
    }

    void savannaMark(Canvas& c, const Mark& k) const {
        const float v = unitOf(k.h * 69069u >> 9);
        const float x = k.x;
        const float y = k.y;

        if (v < 0.45f)
            flatTree(c, k);
        else
            for (int i = -1; i <= 1; ++i)
                line(c, x + static_cast<float>(i) * 2, y, x + static_cast<float>(i) * 3, y - 5, 1, 0x8f7a38, 0.6f);
    }

    void farmlandMark(Canvas&, const Mark&) const {}

    void swampMark(Canvas& c, const Mark& k) const {
        const float v = unitOf(k.h * 69069u >> 9);
        const float x = k.x;
        const float y = k.y;

        for (int i = -1; i <= 1; ++i)
            line(c, x + static_cast<float>(i) * 2, y, x + static_cast<float>(i) * 2.4f, y - 5 - v * 3, 1.1f, 0x363f22,
                 0.7f);
    }

    void desertMark(Canvas&, const Mark&) const {}

    void badlandsMark(Canvas&, const Mark&) const {}

    void tundraMark(Canvas& c, const Mark& k) const {
        const float u = unitOf(k.h * 40503u >> 4);
        const float x = k.x;
        const float y = k.y;

        oval(c, x + 0.7f, y + 0.8f, 1.8f + u * 1.6f, 1.4f + u, 0x5b5a4a, 0.5f);
        oval(c, x, y, 1.7f + u * 1.6f, 1.3f + u, 0xc4c1b0, 0.8f);
    }

    void snowMark(Canvas&, const Mark&) const {}

    void iceMark(Canvas&, const Mark&) const {}

    void volcanicMark(Canvas&, const Mark&) const {}

    void wastelandMark(Canvas& c, const Mark& k) const {
        const float u = unitOf(k.h * 40503u >> 4);
        const float x = k.x;
        const float y = k.y;

        oval(c, x + 1, y + 1, 2.4f + u * 2.4f, 1.8f + u * 1.4f, 0x4a4036, 0.5f);
        oval(c, x, y, 2.2f + u * 2.4f, 1.6f + u * 1.4f, 0x9d907f, 0.9f);
    }

    void paintedMark(Canvas& c, const Mark& k) const {
        switch (k.ground) {
        case Ground::Grass: grassMark(c, k); break;
        case Ground::Forest:
        case Ground::PineForest:
        case Ground::MixedWoods:
            if (isConifer(k, (rollOf(k.h, 11) - 0.5f) * 0.4f))
                conifer(c, k);
            else
                leafyTree(c, k);
            break;
        case Ground::Jungle: jungleTree(c, k); break;
        case Ground::Savanna: savannaMark(c, k); break;
        case Ground::Swamp: swampMark(c, k); break;
        case Ground::Hills: hill(c, k); break;
        case Ground::Rock: mountain(c, k); break;
        case Ground::Tundra: tundraMark(c, k); break;
        case Ground::Wasteland: wastelandMark(c, k); break;
        case Ground::Farmland: farmlandMark(c, k); break;
        case Ground::Desert: desertMark(c, k); break;
        case Ground::Badlands: badlandsMark(c, k); break;
        case Ground::Snow: snowMark(c, k); break;
        case Ground::Ice: iceMark(c, k); break;
        case Ground::Volcanic: volcanicMark(c, k); break;
        }
    }

    void inkMark(Canvas& c, const Mark& k) const {
        const float u = unitOf(k.h * 40503u >> 4), v = unitOf(k.h * 69069u >> 9), x = k.x, y = k.y;
        const float w = 1.25f;
        const auto pen = [&](float x0, float y0, float x1, float y1, float a = 0.9f) {
            line(c, x + x0, y + y0, x + x1, y + y1, w, kInk, a);
        };
        // The upper part of an oval, from one side to the other.
        const auto arc = [&](float cx, float cy, float rx, float ry, float a = 0.9f) {
            float px = cx - rx, py = cy;
            for (int i = 1; i <= 8; ++i) {
                const float t = 3.14159f * static_cast<float>(i) / 8;
                const float qx = cx - rx * std::cos(t), qy = cy - ry * std::sin(t);
                pen(px, py, qx, qy, a);
                px = qx;
                py = qy;
            }
        };
        // Paper under it, so what's behind doesn't show through.
        const auto paper = [&](float cx, float cy, float rx, float ry, std::uint32_t color) {
            oval(c, x + cx, y + cy, rx, ry, color, 1);
        };
        switch (k.ground) {
        case Ground::Grass:
        case Ground::Swamp: {
            const float tall = k.ground == Ground::Swamp ? 7 : 5;
            pen(0, 0, 0, -tall - u * 2);
            pen(-2.5f, 0, -4, -tall + 1);
            pen(2.5f, 0, 4, -tall + 1);
            if (k.ground == Ground::Swamp) {
                pen(-9, 1, 9, 1, 0.8f);
                pen(-4 + u * 6, 4, 6 + u * 6, 4, 0.6f);
            }
            break;
        }
        case Ground::Forest:
        case Ground::PineForest:
        case Ground::MixedWoods: {
            const auto leafy = [&] { // a scalloped crown, shaded on its right
                const float r = (6.5f + u * 3) * k.size;
                pen(-0.8f, r * 0.7f, -0.8f, r + 4);
                pen(0.9f, r * 0.7f, 0.9f, r + 4);
                const int n = 7;
                paper(0, 0, r * 0.98f, r * 0.86f, 0xd2cc9b);
                for (int i = 0; i < n; ++i) {
                    const float a = 6.28318f * (static_cast<float>(i) + unitOf(k.h >> 5)) / n;
                    const float bx = std::cos(a) * r * 0.72f, by = std::sin(a) * r * 0.6f, br = r * 0.42f;
                    float ox = 0, oy = 0;
                    for (int s = 0; s <= 6; ++s) {
                        const float q = a - 1.25f + 2.5f * static_cast<float>(s) / 6;
                        const float qx = bx + std::cos(q) * br, qy = by + std::sin(q) * br;
                        if (s) pen(ox, oy, qx, qy);
                        ox = qx;
                        oy = qy;
                    }
                }
                for (int i = 0; i < 3; ++i) {
                    const float f = static_cast<float>(i);
                    pen(r * (0.25f + 0.2f * f), r * (0.5f - 0.05f * f), r * (0.45f + 0.18f * f),
                        r * (0.05f - 0.12f * f), 0.55f);
                }
            };
            const auto fir = [&] {
                const float w2 = (4.6f + u * 1.4f) * k.size, h = (14 + v * 5) * k.size;
                triangle(c, x - w2, x + w2, x, y - h + 4, y + 4, 0xccc896, 1);
                pen(0, 4, 0, 7);
                for (int s = -1; s <= 1; s += 2) {
                    float ox = 0, oy = 4 - h;
                    for (int i = 1; i <= 3; ++i) {
                        const float f = static_cast<float>(i) / 3, sx = static_cast<float>(s);
                        pen(ox, oy, sx * w2 * (0.25f + 0.75f * f), 4 - h * (1 - f));
                        ox = sx * w2 * (0.25f + 0.75f * f) * 0.5f;
                        oy = 4 - h * (1 - f) - 0.6f;
                        pen(sx * w2 * (0.25f + 0.75f * f), 4 - h * (1 - f), ox, oy);
                    }
                }
                for (int i = 1; i <= 3; ++i) {
                    const float f = static_cast<float>(i) / 3;
                    pen(w2 * 0.12f, 4 - h * (1.12f - f), w2 * (0.1f + 0.5f * f), 3 - h * (1 - f), 0.55f);
                }
            };
            if (isConifer(k, (v - 0.5f) * 0.35f))
                fir();
            else
                leafy();
            break;
        }
        case Ground::Jungle: {
            const float r = (5 + u * 2) * k.size;
            pen(0, r * 0.6f, 0, r + 4);
            paper(0, -1, r * 1.35f, r, 0xc3cc97);
            arc(-r * 0.75f, 1, r * 0.6f, r * 0.8f);
            arc(r * 0.75f, 1, r * 0.6f, r * 0.8f);
            arc(0, -r * 0.35f, r * 0.75f, r * 0.8f);
            pen(-r * 1.3f, 1, r * 1.3f, 1, 0.7f);
            break;
        }
        case Ground::Savanna:
            if (v < 0.55f) {
                pen(0, 0, 0, -8);
                pen(0, -5, 4, -8, 0.7f);
                paper(0, -10, 8, 2.6f, 0xe0cf96);
                arc(0, -8.5f, 8, 4);
                pen(-8, -8.5f, 8, -8.5f);
            } else {
                for (int i = -1; i <= 1; ++i)
                    pen(static_cast<float>(i) * 2, 0, static_cast<float>(i) * 3.4f, -4.5f, 0.7f);
            }
            break;
        case Ground::Hills: {
            const float r = (11 + u * 5) * k.size, h = r * 0.62f;
            paper(0, 0, r - 0.5f, h - 0.5f, 0xddcf9f);
            arc(0, 0, r, h);
            for (int i = 0; i < 4; ++i) {
                const float t = 0.35f + 0.16f * static_cast<float>(i);
                pen(r * t, -h * std::sqrt(1 - t * t) + 1.5f, r * t + 1.5f, -h * std::sqrt(1 - t * t) + 5 + u * 2,
                    0.55f);
            }
            break;
        }
        case Ground::Rock:
        case Ground::Volcanic: {
            const bool cone = k.ground == Ground::Volcanic;
            const float r = (cone ? 13 + u * 3 : 9 + u * 4) * k.size, h = (cone ? 13 + v * 3 : 13 + v * 7) * k.size;
            const float top = cone ? 3.5f : 0;
            triangle(c, x - r, x + r, x, y - h, y, cone ? 0xc4b19b : 0xd8c9a4, 1);
            pen(-r, 0, -top, -h);
            pen(r, 0, top, -h);
            for (int i = 0; i < 5; ++i) {
                const float t = 0.2f + 0.17f * static_cast<float>(i);
                pen(top + (r - top) * t, -h * (1 - t), top + (r - top) * t * 0.35f, -h * (1 - t) + 4 + t * 2, 0.7f);
            }
            if (cone) {
                arc(0, -h, top, 1.5f);
                pen(-top, -h, 0, -h + 1.5f);
                pen(0, -h + 1.5f, top, -h);
                pen(0, -h - 3, 1.5f, -h - 6, 0.6f);
                pen(1.5f, -h - 6, 0, -h - 9, 0.5f);
            }
            break;
        }
        case Ground::Desert:
            if (v < 0.10f)
                arc(0, 0, 9 + u * 5, 3.5f, 0.65f);
            else
                oval(c, x, y, 0.95f, 0.95f, kInk, 0.65f);
            break;
        case Ground::Badlands: {
            const float r = 11 + u * 5, h = 9 + v * 5;
            shape(c, x - r, y - h, x + r, y, 0xdfb68c, [](float, float) { return 1.0f; });
            pen(-r - 2, 0, -r + 1.5f, -h);
            pen(r + 2, 0, r - 1.5f, -h);
            pen(-r + 1.5f, -h, r - 1.5f, -h);
            pen(-r, -h * 0.6f, r * 0.3f, -h * 0.6f, 0.5f);
            for (int i = 0; i < 3; ++i) {
                const float t = r * (0.35f + 0.25f * static_cast<float>(i));
                pen(t, -h + 1, t, -h * 0.25f, 0.6f);
            }
            break;
        }
        case Ground::Tundra:
            if (v < 0.5f)
                pen(-3, 0, 3 + u * 3, 0, 0.6f);
            else
                for (int i = -1; i <= 1; ++i)
                    oval(c, x + static_cast<float>(i) * 3.2f, y - (i == 0 ? 2.0f : 0.0f), 0.9f, 0.9f, kInk, 0.65f);
            break;
        case Ground::Snow:
            pen(-3, 0, 3, 0, 0.55f);
            pen(-1.5f, -2.6f, 1.5f, 2.6f, 0.55f);
            pen(1.5f, -2.6f, -1.5f, 2.6f, 0.55f);
            break;
        default: break;
        }
    }

    const WorldPaint& m_;
    PaintRect r_;
    int c0_ = 0, r0_ = 0, w_ = 0, h_ = 0; // the cells around the piece
    std::vector<float> coast_;
    std::vector<int> here_;                             // terrains near it
    std::array<std::vector<float>, kGroundCount> near_; // and how much of each, spread out
};

std::size_t cellAt(const WorldPaint& m, int col, int row) {
    return static_cast<std::size_t>(row) * static_cast<std::size_t>(m.cols) + static_cast<std::size_t>(col);
}

// What to draw again after the cells in a box changed: edges wander, a coast glows and little pictures reach over.
constexpr int kRedraw = 216;
PaintRect redraw(const WorldPaint& m, int c0, int r0, int c1, int r1) {
    if (c1 < c0 || r1 < r0) return {};
    const int x0 = std::max(0, c0 * kPaintCell - kRedraw), y0 = std::max(0, r0 * kPaintCell - kRedraw);
    const int x1 = std::min(m.width, (c1 + 1) * kPaintCell + kRedraw),
              y1 = std::min(m.height, (r1 + 1) * kPaintCell + kRedraw);
    return {x0, y0, x1 - x0, y1 - y0};
}

// Calls `dab` with every cell within `radius` pixels of a spot and how far it is from it (0 to 1).
PaintRect eachCell(WorldPaint& m, double x, double y, double radius, const std::function<void(int, int, double)>& dab) {
    radius = std::max(1.0, radius);
    const auto cell = [](double v) { return static_cast<int>(std::floor(v / kPaintCell)); };
    const int c0 = std::max(0, cell(x - radius)), c1 = std::min(m.cols - 1, cell(x + radius));
    const int r0 = std::max(0, cell(y - radius)), r1 = std::min(m.rows - 1, cell(y + radius));
    for (int r = r0; r <= r1; ++r)
        for (int c = c0; c <= c1; ++c) {
            const double d = std::hypot((c + 0.5) * kPaintCell - x, (r + 0.5) * kPaintCell - y) / radius;
            if (d < 1) dab(c, r, d);
        }
    return redraw(m, c0, r0, c1, r1);
}

// The terrains a varied brush mixes in, from two noises (0..1): patches of the first, fewer of the second.
Ground companion(Ground ground, float first, float second) {
    static constexpr std::array<std::pair<Ground, Ground>, kGroundCount> kWith = {{
        {Ground::Forest, Ground::Hills},     // grass
        {Ground::Grass, Ground::Hills},      // forest
        {Ground::Swamp, Ground::Grass},      // jungle
        {Ground::Grass, Ground::Hills},      // savanna
        {Ground::Grass, Ground::Forest},     // farmland
        {Ground::Grass, Ground::Forest},     // swamp
        {Ground::Grass, Ground::Rock},       // hills
        {Ground::Hills, Ground::Snow},       // rock
        {Ground::Badlands, Ground::Savanna}, // desert
        {Ground::Desert, Ground::Rock},      // badlands
        {Ground::Snow, Ground::Rock},        // tundra
        {Ground::Tundra, Ground::Ice},       // snow
        {Ground::Snow, Ground::Snow},        // ice
        {Ground::Rock, Ground::Wasteland},   // volcanic
        {Ground::Badlands, Ground::Rock},    // wasteland
        {Ground::Grass, Ground::Rock},       // pine forest
        {Ground::Grass, Ground::Hills},      // mixed woods
    }};
    const auto& with = kWith[static_cast<std::size_t>(ground)];
    return first < 0.33f ? with.first : second < 0.22f ? with.second : ground;
}

constexpr int kBlock = 32; // cells a side of an undo block

} // namespace

const GroundInfo& groundInfo(Ground ground) { return kGrounds[static_cast<std::size_t>(ground)]; }

PaintRect PaintRect::joined(const PaintRect& o) const {
    if (empty()) return o;
    if (o.empty()) return *this;
    const int x0 = std::min(x, o.x), y0 = std::min(y, o.y);
    return {x0, y0, std::max(x + w, o.x + o.w) - x0, std::max(y + h, o.y + o.h) - y0};
}

WorldPaint newWorldPaint(int width, int height, std::uint32_t seed) {
    WorldPaint m;
    m.width = std::clamp(width, 64, 8192);
    m.height = std::clamp(height, 64, 8192);
    m.seed = seed;
    m.cols = (m.width + kPaintCell - 1) / kPaintCell;
    m.rows = (m.height + kPaintCell - 1) / kPaintCell;
    m.land.assign(static_cast<std::size_t>(m.cols) * static_cast<std::size_t>(m.rows), 0);
    return m;
}

PaintRect paintLand(WorldPaint& map, double x, double y, double radius, bool sea) {
    return eachCell(map, x, y, radius, [&](int c, int r, double d) {
        // 128, the coast, is near the brush's edge; the rest of the fade lets a rough coast wander.
        const auto v = static_cast<std::uint8_t>(std::clamp((1 - d) * 1280.0, 0.0, 255.0));
        std::uint8_t& at = map.land[cellAt(map, c, r)];
        at = sea ? std::min(at, static_cast<std::uint8_t>(255 - v)) : std::max(at, v);
    });
}

PaintRect fillLand(WorldPaint& map, const std::vector<std::pair<double, double>>& outline, bool sea) {
    if (outline.size() < 3) return {};
    int c0 = map.cols, c1 = -1, r0 = map.rows, r1 = -1;
    std::vector<double> cuts;
    for (int r = 0; r < map.rows; ++r) {
        const double y = (r + 0.5) * kPaintCell;
        cuts.clear();
        for (std::size_t i = 0; i < outline.size(); ++i) {
            const auto& a = outline[i];
            const auto& b = outline[(i + 1) % outline.size()];
            if ((a.second <= y) != (b.second <= y))
                cuts.push_back(a.first + (y - a.second) / (b.second - a.second) * (b.first - a.first));
        }
        std::sort(cuts.begin(), cuts.end());
        for (std::size_t i = 0; i + 1 < cuts.size(); i += 2) {
            const double from = std::clamp(cuts[i] / kPaintCell - 0.5, 0.0, static_cast<double>(map.cols));
            const double to = std::clamp(cuts[i + 1] / kPaintCell - 0.5, -1.0, static_cast<double>(map.cols - 1));
            for (int c = static_cast<int>(std::ceil(from)); c <= static_cast<int>(std::floor(to)); ++c) {
                map.land[cellAt(map, c, r)] = sea ? 0 : 255;
                c0 = std::min(c0, c);
                c1 = std::max(c1, c);
                r0 = std::min(r0, r);
                r1 = std::max(r1, r);
            }
        }
    }
    return redraw(map, c0, r0, c1, r1);
}

PaintRect paintGround(WorldPaint& map, double x, double y, Ground ground, const PaintBrush& brush) {
    const double soft = std::clamp(brush.softness, 0.0, 1.0);
    return eachCell(map, x, y, brush.radius, [&](int c, int r, double d) {
        double a = std::clamp(brush.strength, 0.0, 1.0);
        if (soft > 0 && d > 1 - soft) a *= 1 - (d - (1 - soft)) / soft;
        Ground lay = ground;
        if (brush.vary) {
            const auto cx = static_cast<float>(c), cy = static_cast<float>(r);
            const auto roll = [&](std::uint32_t salt) {
                return std::clamp((fbm(map.seed + salt, cx / 20, cy / 20) - 0.2f) / 0.6f, 0.0f, 1.0f);
            };
            lay = companion(ground, roll(101), roll(111));
        }
        const std::size_t i = cellAt(map, c, r);
        for (int g = 0; g < kGroundCount; ++g) { // grass is what's left, so it has no layer of its own
            auto& cover = map.covers[static_cast<std::size_t>(g)];
            if (g == 0) continue;
            if (static_cast<Ground>(g) == lay) {
                if (cover.empty()) cover.assign(map.land.size(), 0);
                cover[i] = static_cast<std::uint8_t>(std::min(255.0, std::ceil(cover[i] + (255 - cover[i]) * a)));
            } else if (!cover.empty()) {
                cover[i] = static_cast<std::uint8_t>(cover[i] * (1 - a));
            }
        }
    });
}

void PaintUndo::begin(const WorldPaint& map) { start_ = map; }

bool PaintUndo::end(const WorldPaint& map) {
    Stroke stroke;
    const std::vector<std::uint8_t> none(map.land.size(), 0);
    for (int layer = -1; layer < kGroundCount; ++layer) {
        const auto& was = layer < 0 ? start_.land : start_.covers[static_cast<std::size_t>(layer)];
        const auto& is = layer < 0 ? map.land : map.covers[static_cast<std::size_t>(layer)];
        if (was == is || start_.land.size() != map.land.size()) continue;
        const auto& before = was.empty() ? none : was;
        const auto& after = is.empty() ? none : is;
        for (int r = 0; r < map.rows; r += kBlock)
            for (int c = 0; c < map.cols; c += kBlock) {
                Block b{layer, c, r, {}, {}};
                const int w = std::min(kBlock, map.cols - c), h = std::min(kBlock, map.rows - r);
                for (int y = r; y < r + h; ++y) {
                    const auto from = static_cast<std::ptrdiff_t>(cellAt(map, c, y));
                    b.before.insert(b.before.end(), before.begin() + from, before.begin() + from + w);
                    b.after.insert(b.after.end(), after.begin() + from, after.begin() + from + w);
                }
                if (b.before != b.after) stroke.push_back(std::move(b));
            }
    }
    start_ = {};
    if (stroke.empty()) return false;
    for (const auto& s : undone_) bytes_ -= sizeOf(s);
    undone_.clear();
    bytes_ += sizeOf(stroke);
    done_.push_back(std::move(stroke));
    while (bytes_ > kMaxBytes && done_.size() > 1) {
        bytes_ -= sizeOf(done_.front());
        done_.erase(done_.begin());
    }
    return true;
}

std::size_t PaintUndo::sizeOf(const Stroke& stroke) {
    std::size_t n = 0;
    for (const auto& b : stroke) n += b.before.size() + b.after.size() + sizeof(Block);
    return n;
}

PaintRect PaintUndo::apply(WorldPaint& map, const Stroke& stroke, bool after) {
    PaintRect out;
    for (const auto& b : stroke) {
        auto& data = b.layer < 0 ? map.land : map.covers[static_cast<std::size_t>(b.layer)];
        if (data.empty()) data.assign(map.land.size(), 0);
        const auto& from = after ? b.after : b.before;
        const int w = std::min(kBlock, map.cols - b.col), h = std::min(kBlock, map.rows - b.row);
        for (int y = 0; y < h; ++y)
            std::copy_n(from.begin() + static_cast<std::ptrdiff_t>(y) * w, w,
                        data.begin() + static_cast<std::ptrdiff_t>(cellAt(map, b.col, b.row + y)));
        out = out.joined(redraw(map, b.col, b.row, b.col + w - 1, b.row + h - 1));
    }
    return out;
}

PaintRect PaintUndo::undo(WorldPaint& map) {
    if (done_.empty()) return {};
    const PaintRect out = apply(map, done_.back(), false);
    undone_.push_back(std::move(done_.back()));
    done_.pop_back();
    return out;
}

PaintRect PaintUndo::redo(WorldPaint& map) {
    if (undone_.empty()) return {};
    const PaintRect out = apply(map, undone_.back(), true);
    done_.push_back(std::move(undone_.back()));
    undone_.pop_back();
    return out;
}

std::vector<std::uint8_t> drawWorldPaint(const WorldPaint& map, PaintRect piece, int threads) {
    const int x0 = std::clamp(piece.x, 0, map.width), y0 = std::clamp(piece.y, 0, map.height);
    piece = {x0, y0, std::clamp(piece.x + piece.w, x0, map.width) - x0,
             std::clamp(piece.y + piece.h, y0, map.height) - y0};
    if (piece.empty()) return {};
    if (threads <= 0) threads = static_cast<int>(std::max(1u, std::thread::hardware_concurrency()));
    // Bands of whole cells, so each thread draws its own rows.
    const int bands = std::clamp(piece.h / 64, 1, threads);
    std::vector<std::uint8_t> out(static_cast<std::size_t>(piece.w) * static_cast<std::size_t>(piece.h) * 4);
    const auto band = [&](int i) {
        const int from = piece.h * i / bands, to = piece.h * (i + 1) / bands;
        const Canvas c = Piece(map, {piece.x, piece.y + from, piece.w, to - from}).draw();
        std::copy(c.px.begin(), c.px.end(),
                  out.begin() + static_cast<std::ptrdiff_t>(from) * static_cast<std::ptrdiff_t>(piece.w) * 4);
    };
    std::vector<std::thread> workers;
    for (int i = 1; i < bands; ++i) workers.emplace_back(band, i);
    band(0);
    for (auto& w : workers) w.join();
    return out;
}

} // namespace dnd
