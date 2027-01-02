// A piece of a painted map: its data spread out, the ground's and the sea's colors, and where little pictures stand.
#include "core/world_paint_art.h"

namespace dnd::paint {

const Art* artOf(Ground ground) {
    if (ground == Ground::Ashen) return &kAshen;
    static constexpr int kFirst = static_cast<int>(Ground::SnowyMountains);
    static constexpr std::array<const Art*, kGroundCount - kFirst> kArt = {
        &kSnowyMountains, &kSnowyForest, &kAutumnForest,    &kFlowerMeadow, &kBeach,          &kMangrove,
        &kSaltFlats,      &kSteppe,      &kEnchantedForest, &kDeadForest,   &kGiantMushrooms, &kCrystalFields,
        nullptr,          &kShallows,    &kDeepOcean,       &kCoralReef,    &kKelpForest,     &kRockyShoals,
        &kPackIce,        &kCursedSea,   &kGlowingSea,      &kBoilingSea,   &kCobbles,        &kBeatenEarth,
        &kGardens,        &kLavaField,   &kMoltenLava,      &kBurntForest,  &kSulfurSprings,  &kOliveGrass,
        &kDarkMoss,       &kJungleFloor, &kPaleSand,        &kCopperSand,   &kDryOchre,       &kBlackRock,
        &kGraySea};
    const int i = static_cast<int>(ground) - kFirst;
    return i < 0 ? nullptr : kArt[static_cast<std::size_t>(i)];
}

float seaBorder(const Piece& p, float amount, float w, float x, float y) {
    if (amount >= 0.99f) return w;
    float all = 0;
    const float wx = x + p.wander(71, x, y), wy = y + p.wander(81, x, y);
    for (const int g : p.seaHere_)
        if (const auto& near = p.near_[static_cast<std::size_t>(g)]; !near.empty()) all += p.around(near, wx, wy);
    return w + 2.6f * ramp(0, 0.4f, 1 - all) * ramp(0, 0.2f, amount);
}

float Piece::bareOfSnow(float x, float y) const { // how much snow still has to fall there in winter
    float own = 0;                                // it has its own, or it's too hot for any
    for (const Ground g : {Ground::Snow, Ground::Ice, Ground::SnowyForest, Ground::SnowyMountains, Ground::LavaField,
                           Ground::MoltenLava, Ground::SulfurSprings})
        own += amountAt(g, x, y);
    return 1 - ramp(0.45f, 0.95f, own);
}

Canvas Piece::draw() {
    Canvas out(r_.w, r_.h);
    for (int y = 0; y < r_.h; ++y)
        for (int x = 0; x < r_.w; ++x) {
            const Rgb c = pixel(static_cast<float>(r_.x + x) + 0.5f, static_cast<float>(r_.y + y) + 0.5f);
            std::uint8_t* p =
                &out.px[(static_cast<std::size_t>(y) * static_cast<std::size_t>(r_.w) + static_cast<std::size_t>(x)) *
                        4];
            p[0] = static_cast<std::uint8_t>(std::clamp(c.r + 0.5f, 0.0f, 255.0f));
            p[1] = static_cast<std::uint8_t>(std::clamp(c.g + 0.5f, 0.0f, 255.0f));
            p[2] = static_cast<std::uint8_t>(std::clamp(c.b + 0.5f, 0.0f, 255.0f));
        }
    // The season on each spot of the ground, or of what stands on it.
    const auto season = [&](const auto& change) {
        for (int y = 0; y < r_.h; ++y)
            for (int x = 0; x < r_.w; ++x) {
                const float px = static_cast<float>(r_.x + x) + 0.5f, py = static_cast<float>(r_.y + y) + 0.5f;
                if (shoreAt(px, py) < 0 || paths_.waterAt(px, py).in > 0) continue;
                std::uint8_t* p = &out.px[(static_cast<std::size_t>(y) * static_cast<std::size_t>(r_.w) +
                                           static_cast<std::size_t>(x)) *
                                          4];
                const std::uint32_t q = packed(
                    change(Rgb{static_cast<float>(p[0]), static_cast<float>(p[1]), static_cast<float>(p[2])}, px, py));
                p[0] = static_cast<std::uint8_t>(q >> 16), p[1] = static_cast<std::uint8_t>(q >> 8 & 255),
                p[2] = static_cast<std::uint8_t>(q & 255);
            }
    };
    if (m_.weather == Weather::Rain) season([&](Rgb c, float x, float y) { return weathered(m_, x, y, c, 0.03f); });
    if (m_.weather == Weather::Winter)
        season([&](Rgb c, float x, float y) {
            const float bare = m_.look == PaintLook::Ink ? 1.0f : bareOfSnow(x, y);
            return bare > 0 ? mix(c, weathered(m_, x, y, c, 1.0f), bare) : c;
        });
    drawMarks(out);
    // What was drawn on the ground shows through the snow: a little of the beds, more of the woods.
    static constexpr Ground kLow[] = {Ground::Farmland, Ground::Gardens,   Ground::Hills,
                                      Ground::Swamp,    Ground::Desert,    Ground::Beach,
                                      Ground::Badlands, Ground::SaltFlats, Ground::Wasteland},
                            kHigh[] = {Ground::Jungle,       Ground::Mangrove,        Ground::DeadForest,
                                       Ground::BurntForest,  Ground::EnchantedForest, Ground::GiantMushrooms,
                                       Ground::CrystalFields};
    const auto there = [&](Ground g) { return !near_[static_cast<std::size_t>(g)].empty(); };
    if (m_.weather == Weather::Winter && (std::any_of(std::begin(kLow), std::end(kLow), there) ||
                                          std::any_of(std::begin(kHigh), std::end(kHigh), there)))
        season([&](Rgb c, float x, float y) {
            float low = 0, high = 0;
            for (const Ground g : kLow) low += amountAt(g, x, y);
            for (const Ground g : kHigh) high += amountAt(g, x, y);
            if (low + high <= 0) return c;
            c = mix(c, weathered(m_, x, y, c, 0.92f), 0.8f * ramp(0, 0.4f, low));
            return mix(c, weathered(m_, x, y, c, 0.7f), 0.5f * ramp(0, 0.4f, high));
        });
    if (m_.weather == Weather::Autumn) // greens turn golden, leaves lie on them
        season([&](Rgb c, float x, float y) {
            if (c.g > c.r) c = {c.r + (c.g - c.r) * 0.95f, c.g * 0.93f, c.b + (c.g - c.b) * 0.1f};
            return weathered(m_, x, y, c, 0.4f);
        });
    paths_.draw(out, [this](float x, float y) { return shoreAt(x, y); });
    return out;
}

float Piece::sample(const std::vector<std::uint8_t>& data, int cols, int rows, float cx, float cy) {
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

bool Piece::covered(int g) const {
    const auto& data = paintLayer(m_, g);
    for (int y = std::max(0, r0_); y < std::min(m_.rows, r0_ + h_); ++y)
        for (int x = std::max(0, c0_); x < std::min(m_.cols, c0_ + w_); ++x)
            if (data[static_cast<std::size_t>(y) * static_cast<std::size_t>(m_.cols) + static_cast<std::size_t>(x)])
                return true;
    return false;
}

std::vector<float> Piece::averaged(std::vector<std::uint64_t> v, int reach) const {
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

void Piece::spread(int g) {
    const auto& data = paintLayer(m_, g);
    std::vector<std::uint64_t> v;
    v.reserve(static_cast<std::size_t>(w_) * static_cast<std::size_t>(h_));
    for (int y = 0; y < h_; ++y)
        for (int x = 0; x < w_; ++x) {
            const int c = std::clamp(c0_ + x, 0, m_.cols - 1), r = std::clamp(r0_ + y, 0, m_.rows - 1);
            v.push_back(
                data[static_cast<std::size_t>(r) * static_cast<std::size_t>(m_.cols) + static_cast<std::size_t>(c)]);
        }
    const int reach = static_cast<int>(std::lround(std::clamp(m_.blend, 0.0, 1.0) * kSpread));
    auto& out = near_[static_cast<std::size_t>(g)];
    out = averaged(v, reach);
    if (reach == 0) return;
    // A small patch would fade away altogether, so its middle gets most of what it lost back.
    const std::vector<float> close = averaged(std::move(v), (reach + 2) / 3);
    for (std::size_t i = 0; i < out.size(); ++i) out[i] += close[i] * (close[i] - out[i]) * 0.4f;
}

void Piece::distanceLine(std::vector<float>& f, std::vector<float>& d, std::vector<int>& v, std::vector<float>& z) {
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

std::vector<float> Piece::distances(const std::vector<std::uint8_t>& land, std::uint8_t to) const {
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

void Piece::measureCoast() {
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
    const float most = m_.coast == CoastStyle::Lines ? 38.0f : 20.0f; // cells; its glow goes farther out
    for (std::size_t i = 0; i < raw.size(); ++i)
        raw[i] = std::clamp(land[i] ? toSea[i] - 0.5f : 0.5f - toLand[i], -most, most) * kCell;
    coast_ = raw; // smoothed, so the coast isn't made of little squares
    for (std::size_t y = 1; y + 1 < H; ++y)
        for (std::size_t x = 1; x + 1 < W; ++x) {
            const std::size_t i = y * W + x;
            coast_[i] = (raw[i] * 4 + (raw[i - 1] + raw[i + 1] + raw[i - W] + raw[i + W]) * 2 + raw[i - W - 1] +
                         raw[i - W + 1] + raw[i + W - 1] + raw[i + W + 1]) /
                        16;
        }
}

float Piece::around(const std::vector<float>& v, float x, float y) const {
    const float cx = x / kCell - 0.5f, cy = y / kCell - 0.5f;
    const int ix = floorOf(cx), iy = floorOf(cy);
    const float fx = cx - static_cast<float>(ix), fy = cy - static_cast<float>(iy);
    const auto W = static_cast<std::size_t>(w_);
    const std::size_t i = static_cast<std::size_t>(iy - r0_) * W + static_cast<std::size_t>(ix - c0_);
    const float top = v[i] + (v[i + 1] - v[i]) * fx, bottom = v[i + W] + (v[i + W + 1] - v[i + W]) * fx;
    return top + (bottom - top) * fy;
}

float Piece::poolStands(float x, float y, float in) const {
    if (in < -1.8f || in > 0.9f) return 1;
    float deepest = in;
    for (const float far : {2.5f, 5.0f})
        for (int i = 0; i < 8; ++i) {
            const float turn = 0.7854f * static_cast<float>(i);
            deepest = std::max(deepest, waterAt(x + far * std::cos(turn), y + far * std::sin(turn)));
            if (deepest > 0.9f) return 1;
        }
    return ramp(0.4f, 0.9f, deepest);
}

float Piece::coldBorder(float amount, float w, float x, float y, Ground other) const {
    if (amount >= 0.99f) return std::max(w, 1.8f);
    const auto& beside = near_[static_cast<std::size_t>(other)];
    const float also = beside.empty() ? 0 : around(beside, x + wander(71, x, y), y + wander(81, x, y));
    const auto blend = static_cast<float>(std::clamp(m_.blend, 0.0, 1.0));
    const float most = ramp(0.75f, 1, blend); // with the widest blending the patches scatter farther
    // Of about 10 to 30 pixels, turned different ways so they don't follow the picture's sides.
    const float patch = noise(m_.seed + 33, (x + y * 0.5f) / 27, (y - x * 0.4f) / 21) * 0.6f +
                        noise(m_.seed + 34, (x - y * 0.6f) / 12, (y + x * 0.5f) / 10) * 0.4f;
    const float spread = (ramp(0.2f + 0.1f * most, 0.8f - 0.1f * most, patch) - 0.5f) * (0.8f + 1.1f * most);
    const float over = (amount + also + spread - 0.5f) * 2.2f;
    const float own = (amount - also + (other == Ground::Ice ? spread : -spread) * ramp(0, 0.25f, also)) * 1.2f;
    const float there = 0.5f + std::clamp(over, -1.3f, 1.3f) + (also > 0 ? std::min(0.0f, own) : 0.0f);
    return w + (there - w) * std::min(1.0f, blend * 2);
}

float Piece::wander(std::uint32_t salt, float x, float y) const {
    return (fbm(m_.seed + salt, x / 46, y / 46) - 0.5f) * 44;
}

float Piece::ownBorder(Ground ground, float amount, float w, float x, float y) const {
    if (const Art* art = artOf(ground)) return art->border ? art->border(*this, amount, w, x, y) : w;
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
    case Ground::Wasteland: return wastelandBorder(amount, w, x, y);
    default: return w;
    }
}

// Terrains with a clear edge on parchment too.
static bool sharpOnParchment(Ground g) {
    return g == Ground::Gardens || g == Ground::LavaField || g == Ground::MoltenLava;
}

void Piece::weightsAt(float x, float y, Weights& out, Weights& plain, bool sea) const {
    out.fill(0);
    plain.fill(0);
    const auto& here = sea ? seaHere_ : landHere_;
    const int rest = static_cast<int>(restOf(sea));
    const float wx = x + (fbm(m_.seed + 71, x / 46, y / 46) - 0.5f) * 44,
                wy = y + (fbm(m_.seed + 81, x / 46, y / 46) - 0.5f) * 44;
    float all = 0;
    for (const int g : here) {
        const auto i = static_cast<std::size_t>(g);
        if (g != rest) all += plain[i] = around(near_[i], wx, wy);
    }
    plain[static_cast<std::size_t>(rest)] = std::max(0.0f, 1 - all);
    const auto blend = static_cast<float>(std::clamp(m_.blend, 0.0, 1.0));
    const float band = 0.16f + 0.7f * blend;
    float best = 0;
    for (const int g : here) {
        const auto i = static_cast<std::size_t>(g);
        if (plain[i] <= 0.01f) continue;
        // Broad and fine patches of one reach into the other before it gives way.
        const auto salt = static_cast<std::uint32_t>(i);
        float w = plain[i] + (noise(m_.seed + 91 + salt, x / 7, y / 7) - 0.5f) * 0.25f;
        if (blend > 0) w += (noise(m_.seed + 121 + salt, x / 24, y / 24) - 0.5f) * 0.4f * blend;
        if (m_.look == PaintLook::Painted || sharpOnParchment(static_cast<Ground>(i)))
            w = ownBorder(static_cast<Ground>(i), plain[i], w, x, y);
        else if (i == static_cast<std::size_t>(Ground::Farmland) && plain[i] < 0.99f) // field by field
            w += (unitOf(fieldAt(m_.look, m_.seed, x, y).id >> 3) - 0.5f) * 0.7f * blend;
        out[i] = std::max(0.001f, w);
        best = std::max(best, out[i]);
    }
    float sum = 0;
    for (const int g : here) {
        float& w = out[static_cast<std::size_t>(g)];
        w = w > 0 ? std::max(0.0f, w - best + band) : 0;
        sum += w *= w;
    }
    for (const int g : here) out[static_cast<std::size_t>(g)] /= sum;
    // See-through terrains mix evenly, by how much there is of each.
    const float sheer = sheerAt(x, y);
    if (sheer <= 0) return;
    float total = 0;
    for (const int g : here) total += plain[static_cast<std::size_t>(g)];
    for (const int g : here) {
        float& w = out[static_cast<std::size_t>(g)];
        w += (plain[static_cast<std::size_t>(g)] / total - w) * sheer;
    }
    // But a pool is water, or it isn't there.
    constexpr auto kSwamp = static_cast<std::size_t>(Ground::Swamp);
    if (sea || m_.look == PaintLook::Ink || plain[kSwamp] <= 0) return;
    const float in = swampWater(m_.seed, x, y, plain[kSwamp] * inland(x, y));
    if (in <= -1.8f) return;
    const float pool = ramp(-1.8f, -0.8f, in) * poolStands(x, y, in) * sheer;
    for (const int g : here) {
        float& w = out[static_cast<std::size_t>(g)];
        w += ((static_cast<std::size_t>(g) == kSwamp ? 1.0f : 0.0f) - w) * pool;
    }
}

float Piece::shoreAt(float x, float y) const {
    return coastAt(x, y) +
           (noise(m_.seed + 95, x / 6, y / 6) - 0.5f) * 5 * static_cast<float>(std::min(1.0, m_.rough * 2));
}

Rgb Piece::pixel(float x, float y) const {
    const bool ink = m_.look == PaintLook::Ink;
    const float shore = shoreAt(x, y);
    if (const PathArt::Water& w = paths_.waterAt(x, y); w.in > -16 && shore > -14) {
        // The river and the sea are one water: where they meet, their edges run into each other and the river's banks
        // open toward the sea.
        const float close = std::max(0.0f, 12 - std::abs(shore + w.in));
        const float edge = std::min(shore, -w.in) - close * close / 48;
        Rgb out;
        if (edge < 1) {
            const float k = ramp(0, 46, shore);
            out = k < 1 ? sea(x, y, std::min(edge, 0.0f)) : Rgb{};
            if (k > 0) out = mix(out, paths_.river(x, y, w), k);
        }
        if (edge > -1) {
            Rgb ground = land(x, y, shore);
            if (!ink) ground = mix(ground, rgb(0x55703a), (1 - ramp(1, 9, edge)) * 0.4f); // green along it
            out = edge < 1 ? mix(out, ground, std::clamp(edge + 0.5f, 0.0f, 1.0f)) : ground;
        }
        const float line = std::min(ink ? 1.5f : 1.1f, 0.5f + w.half * 0.25f);
        const float dark = std::clamp(line + 0.5f - std::abs(edge), 0.0f, 1.0f);
        return mix(out, ink ? rgb(kInk) : rgb(0x2f4038), dark * (ink ? 0.92f : 0.65f));
    }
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
    if (!ink && m_.coast == CoastStyle::Lines) { // a pale edge, and the land gets darker toward it
        if (shore > 0) out = mix(out, lit(mix(out, rgb(0x6b4f2c), 0.3f), 0.78f), 1 - ramp(0, 32, shore));
        return mix(out, rgb(0xb29a78), dark * 0.85f);
    }
    return mix(out, ink ? rgb(kInk) : rgb(0x3a3c2c), dark * (ink ? 0.92f : 0.7f));
}

Rgb Piece::land(float x, float y, float shore) const {
    Weights w;
    Weights plain;
    weightsAt(x, y, w, plain);
    Rgb out;
    float drawn = 0;
    if (m_.look == PaintLook::Ink) {
        for (const int g : landHere_) {
            const auto i = static_cast<std::size_t>(g);
            if (w[i] <= 0) continue;
            const Rgb tint = inkTint(static_cast<Ground>(i));
            out = {out.r + tint.r * w[i], out.g + tint.g * w[i], out.b + tint.b * w[i]};
            drawn += inkTexture(static_cast<Ground>(i), m_.seed, x, y) * w[i];
        }
        return mix(mix(parchment(m_.seed, x, y), out, 0.42f), rgb(kInk), drawn);
    }
    for (const int g : landHere_) {
        const auto i = static_cast<std::size_t>(g);
        if (w[i] <= 0) continue;
        float amount = plain[i], water = 1;
        if (i == static_cast<std::size_t>(Ground::Swamp)) {
            amount *= inland(x, y);
            water = poolStands(x, y, swampWater(m_.seed, x, y, amount));
        }
        const Rgb c = paintedGround(static_cast<Ground>(i), m_.seed, x, y, amount, water);
        out = {out.r + c.r * w[i], out.g + c.g * w[i], out.b + c.b * w[i]};
    }
    float cold = w[static_cast<std::size_t>(Ground::Snow)] + w[static_cast<std::size_t>(Ground::Ice)];
    for (const int g : landHere_)
        if (const Art* art = artOf(static_cast<Ground>(g))) cold += w[static_cast<std::size_t>(g)] * (1 - art->beach);
    return mix(out, rgb(0xdcc794), (1 - ramp(3, 10, shore)) * 0.7f * (1 - std::min(1.0f, cold))); // a thin beach
}

Rgb Piece::sea(float x, float y, float shore) const {
    const float out = -shore; // pixels from the coast
    const bool ink = m_.look == PaintLook::Ink;
    const float swell = fbm(m_.seed + 96, x / 130, y / 90);
    Rgb c = ink ? mix(parchment(m_.seed, x, y), rgb(0x9fb3ab), 0.42f + swell * 0.12f)
                : lit(mix(rgb(0x2a5674), rgb(0x34688a), swell), 1 + (noise(m_.seed + 97, x / 9, y / 3) - 0.5f) * 0.03f);
    float covered = 0; // by sea terrains
    if (seaHere_.size() > 1) {
        Weights w, plain;
        weightsAt(x, y, w, plain, true);
        const Rgb open = c;
        Rgb all;
        float drawn = 0;
        for (const int g : seaHere_) {
            const auto i = static_cast<std::size_t>(g);
            if (w[i] <= 0) continue;
            const auto ground = static_cast<Ground>(g);
            Rgb own = open;
            if (ground != Ground::OpenSea) {
                covered += w[i] * (ground == Ground::GraySea ? 0.4f : 1.0f); // plain water: the coast still shows
                if (ink) {
                    own = mix(open, inkTint(ground), 0.42f);
                    drawn += inkTexture(ground, m_.seed, x, y) * w[i];
                } else {
                    Spot s = spotAt(m_.seed, x, y, plain[i]);
                    s.shore = out;
                    s.under = open;
                    s.sea = 1 - plain[static_cast<std::size_t>(Ground::OpenSea)];
                    own = artOf(ground)->ground(s);
                }
            }
            all = {all.r + own.r * w[i], all.g + own.g * w[i], all.b + own.b * w[i]};
        }
        c = mix(all, rgb(kInk), drawn);
    }
    const float clear = 1 - 0.55f * covered; // the coast's own colors, weaker over a terrain
    if (m_.coast == CoastStyle::Glow) {
        const float glow = std::exp(-out / (ink ? 22.0f : 26.0f));
        c = ink ? mix(c, rgb(0x6f847c), glow * 0.7f * clear) : mix(c, rgb(0x7fc4c4), glow * 0.85f * clear);
    } else if (m_.coast == CoastStyle::Ripples) {
        const float wander = (noise(m_.seed + 98, x / 24, y / 24) - 0.5f) * 3;
        float line = 0, at = 8, gap = 9;
        for (int i = 0; i < 4; ++i) {
            const float d = std::abs(out + wander - at);
            line = std::max(line, std::clamp(1.4f - d, 0.0f, 1.0f) * (0.85f - 0.18f * static_cast<float>(i)));
            at += gap;
            gap += 3;
        }
        if (!ink) c = mix(c, rgb(0x4f8fa6), std::exp(-out / 34) * 0.6f * clear);
        c = mix(c, ink ? rgb(kInk) : rgb(0xc4e4e6), line * (ink ? 0.8f : 0.7f));
    } else if (m_.coast == CoastStyle::Lines) {
        // A wide, soft glow, and three thin lines that follow the coast, each fainter than the one before it.
        const float near = 1 - std::clamp(out / 148, 0.0f, 1.0f);
        c = mix(c, ink ? rgb(0x7f938a) : rgb(0x8fb8b8), (0.55f * near + 0.45f * near * near) * (ink ? 0.4f : 0.46f));
        for (int i = 0; i < 3; ++i) {
            const float d = std::abs(out - 9 - 9 * static_cast<float>(i));
            c = mix(c, ink ? rgb(kInk) : rgb(0xbfe0de),
                    std::clamp(1.5f - d, 0.0f, 1.0f) * (0.75f - 0.2f * static_cast<float>(i)) * (ink ? 0.8f : 1.0f));
        }
    }
    return c;
}

bool Piece::isWoods(Ground g) {
    return g == Ground::Forest || g == Ground::PineForest || g == Ground::MixedWoods || g == Ground::Jungle;
}

std::pair<float, float> Piece::spacing(Ground ground, bool ink) {
    if (const Art* art = artOf(ground)) return ink ? art->inkSpacing : art->spacing;
    switch (ground) {
    case Ground::Grass: return ink ? std::pair{58.0f, 0.55f} : std::pair{22.0f, 0.75f};
    case Ground::Forest: return ink ? std::pair{21.0f, 1.0f} : std::pair{13.0f, 1.0f};
    case Ground::PineForest: return ink ? std::pair{15.0f, 1.0f} : std::pair{13.0f, 1.0f};
    case Ground::MixedWoods: return ink ? std::pair{17.0f, 1.0f} : std::pair{13.0f, 1.0f};
    case Ground::Jungle: return ink ? std::pair{17.0f, 1.0f} : std::pair{12.0f, 1.0f};
    case Ground::Savanna: return ink ? std::pair{44.0f, 0.75f} : std::pair{25.0f, 0.75f};
    case Ground::Farmland: return ink ? std::pair{0.0f, 0.0f} : std::pair{kFieldGap, 1.0f};
    case Ground::Swamp: return ink ? std::pair{30.0f, 0.8f} : std::pair{13.0f, 0.9f};
    case Ground::Hills: return ink ? std::pair{36.0f, 0.9f} : std::pair{29.0f, 0.95f};
    case Ground::Rock: return ink ? std::pair{30.0f, 0.95f} : std::pair{24.0f, 0.95f};
    case Ground::Desert: return ink ? std::pair{15.0f, 0.9f} : std::pair{34.0f, 0.8f};
    case Ground::Badlands: return ink ? std::pair{44.0f, 0.85f} : std::pair{31.0f, 0.75f};
    case Ground::Tundra: return ink ? std::pair{24.0f, 0.75f} : std::pair{23.0f, 0.62f};
    case Ground::Snow: return ink ? std::pair{38.0f, 0.6f} : std::pair{24.0f, 0.8f};
    case Ground::Ice: return ink ? std::pair{0.0f, 0.0f} : std::pair{34.0f, 0.8f};
    case Ground::Wasteland: return ink ? std::pair{0.0f, 0.0f} : std::pair{28.0f, 0.64f};
    default: return {0.0f, 0.0f};
    }
}

void Piece::drawMarks(Canvas& out) const {
    const bool ink = m_.look == PaintLook::Ink;
    std::vector<Mark> marks;
    std::vector<int> grounds = landHere_;
    grounds.insert(grounds.end(), seaHere_.begin(), seaHere_.end());
    for (const int g : grounds) {
        const auto ground = static_cast<Ground>(g);
        const bool onSea = groundInfo(ground).sea;
        const Art* art = artOf(ground);
        const auto [gap, chance] = m_.above ? aboveSpacing(ground, ink) : spacing(ground, ink);
        if (gap <= 0) continue;
        const auto cell = [gap = gap](int v) { return floorOf(static_cast<float>(v) / gap); };
        for (int j = cell(r_.y - kMarkReach) - 1; j <= cell(r_.y + r_.h + kMarkReach); ++j)
            for (int i = cell(r_.x - kMarkReach) - 1; i <= cell(r_.x + r_.w + kMarkReach); ++i) {
                const std::uint32_t h = hashOf(m_.seed + 200 + static_cast<std::uint32_t>(g), i, j);
                if (unitOf(h * 2654435761u >> 8) >= chance) continue;
                // Every second row is moved over by half, so they don't line up. Painted woods stand anyhow.
                const bool wide =
                    !ink && (ground == Ground::Rock || ground == Ground::Hills || ground == Ground::Savanna ||
                             ground == Ground::Desert || ground == Ground::Badlands || ground == Ground::Wasteland);
                const bool cold = !ink && (ground == Ground::Tundra || ground == Ground::Snow || ground == Ground::Ice);
                const bool woods = !ink && (art ? art->glades : isWoods(ground));
                const float loose = woods || wide || cold || (art && !ink) ? 1.0f : 0.6f, from = (1 - loose) / 2;
                const float x = (static_cast<float>(i) + from + loose * unitOf(h) + (j & 1 ? 0.5f : 0.0f)) * gap;
                const float y = (static_cast<float>(j) + from + loose * unitOf(h >> 16)) * gap;
                if (woods && fbm(m_.seed + 131, x / 30, y / 30) < 0.22f + 0.09f * rollOf(h, 9)) continue; // a glade
                if (x < static_cast<float>(r_.x - kMarkReach) || x > static_cast<float>(r_.x + r_.w + kMarkReach) ||
                    y < static_cast<float>(r_.y - kMarkReach) || y > static_cast<float>(r_.y + r_.h + kMarkReach))
                    continue;
                if (x < 0 || y < 0 || x >= static_cast<float>(m_.width) || y >= static_cast<float>(m_.height)) continue;
                const float room = art ? art->room : wide ? 22.0f : gap > 24 ? 14.0f : 9.0f;
                if ((onSea ? -coastAt(x, y) : coastAt(x, y)) < room) continue;
                const bool large = ground == Ground::Rock || ground == Ground::Hills ||
                                   ground == Ground::SnowyMountains || ground == Ground::Badlands;
                if (!onSea && paths_.any() && paths_.blocks(x, y, large ? 13.0f : 3.0f, large ? 30.0f : 20.0f))
                    continue;
                Weights w;
                Weights plain;
                weightsAt(x, y, w, plain, onSea);
                // Toward a border they get fewer and smaller.
                const float thick = plain[static_cast<std::size_t>(g)];
                const float some = static_cast<float>(std::clamp(m_.blend, 0.0, 1.0)) * 0.42f;
                // Where terrains lie see-through over each other, as many as there is of the terrain, and full-sized.
                const float chosen = unitOf(h * 48271u >> 7), sheer = sheerAt(x, y);
                const float least = 0.5f + (chosen - 0.5f) * 2 * some;
                if (thick < least + (std::max(0.02f, chosen) - least) * sheer) continue;
                if (sheer > 0 && !onSea && !ink && ground != Ground::Swamp &&
                    plain[static_cast<std::size_t>(Ground::Swamp)] > 0 && waterAt(x, y) > -10)
                    continue; // not in a pool
                const float size = 0.6f + 0.4f * ramp(0.1f, 0.75f, thick);
                marks.push_back({x, y, ground, h, size + (1 - size) * sheer});
            }
    }
    std::sort(marks.begin(), marks.end(), [](const Mark& a, const Mark& b) { // the nearer ones over the farther
        return a.y != b.y ? a.y < b.y : a.x != b.x ? a.x < b.x : a.ground < b.ground;
    });
    if (m_.above) {
        heights(out, marks);
        marks.erase(std::remove_if(marks.begin(), marks.end(), [](const Mark& k) { return heightOf(k.ground); }),
                    marks.end());
        // None is nearer than another; the wider trees are the taller ones, near enough.
        std::sort(marks.begin(), marks.end(), [](const Mark& a, const Mark& b) {
            const float p = rollOf(a.h, 3), q = rollOf(b.h, 3);
            return p != q ? p < q : a.x != b.x ? a.x < b.x : a.y < b.y;
        });
    }
    for (const auto& k : marks)
        if (m_.above && ink && aboveInk(out, k))
            continue;
        else if (ink)
            inkMark(out, k);
        else
            paintedMark(out, k);
}

void Piece::paintedMark(Canvas& c, const Mark& k) const {
    if (const Art* art = artOf(k.ground)) {
        if (art->mark) art->mark(*this, c, k);
        return;
    }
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
    default: break;
    }
}

void Piece::inkMark(Canvas& c, const Mark& k) const {
    if (const Art* art = artOf(k.ground)) {
        if (art->ink) art->ink(*this, c, k);
        return;
    }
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
                pen(r * (0.25f + 0.2f * f), r * (0.5f - 0.05f * f), r * (0.45f + 0.18f * f), r * (0.05f - 0.12f * f),
                    0.55f);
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
            for (int i = -1; i <= 1; ++i) pen(static_cast<float>(i) * 2, 0, static_cast<float>(i) * 3.4f, -4.5f, 0.7f);
        }
        break;
    case Ground::Hills: {
        const float r = (11 + u * 5) * k.size, h = r * 0.62f;
        paper(0, 0, r - 0.5f, h - 0.5f, 0xddcf9f);
        arc(0, 0, r, h);
        for (int i = 0; i < 4; ++i) {
            const float t = 0.35f + 0.16f * static_cast<float>(i);
            pen(r * t, -h * std::sqrt(1 - t * t) + 1.5f, r * t + 1.5f, -h * std::sqrt(1 - t * t) + 5 + u * 2, 0.55f);
        }
        break;
    }
    case Ground::Rock: {
        const float r = (9 + u * 4) * k.size, h = (13 + v * 7) * k.size;
        triangle(c, x - r, x + r, x, y - h, y, 0xd8c9a4, 1);
        pen(-r, 0, 0, -h);
        pen(r, 0, 0, -h);
        for (int i = 0; i < 5; ++i) {
            const float t = 0.2f + 0.17f * static_cast<float>(i);
            pen(r * t, -h * (1 - t), r * t * 0.35f, -h * (1 - t) + 4 + t * 2, 0.7f);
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
        if (m_.weather == Weather::Winter && u < 0.75f) break;
        pen(-3, 0, 3, 0, 0.55f);
        pen(-1.5f, -2.6f, 1.5f, 2.6f, 0.55f);
        pen(1.5f, -2.6f, -1.5f, 2.6f, 0.55f);
        break;
    default: break;
    }
}

} // namespace dnd::paint
