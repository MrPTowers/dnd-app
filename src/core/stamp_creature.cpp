#include "core/stamp_creature.h"

#include "core/world_paint_piece.h"

#include <algorithm>
#include <cmath>

namespace dnd::stamps {

namespace {

constexpr int kFine = 2;

float ease(float a, float b, float x) {
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

// How far a spot is from a limb's edge (inside: negative), and where along it.
struct Near {
    float d = 1e9f, r = 1, along = 0, side = 0; // side: -1 on its left edge .. 1 on its right
};
Near nearest(const Limb& l, const std::vector<float>& lengths, float x, float y,
             const std::vector<std::size_t>* only = nullptr) {
    Near out;
    const std::size_t count = only ? only->size() : l.size() - 1;
    for (std::size_t n = 0; n < count; ++n) {
        const std::size_t i = only ? (*only)[n] : n;
        const float dx = l[i + 1].x - l[i].x, dy = l[i + 1].y - l[i].y, len2 = std::max(1e-6f, dx * dx + dy * dy);
        const float t = std::clamp(((x - l[i].x) * dx + (y - l[i].y) * dy) / len2, 0.0f, 1.0f);
        const float ex = x - l[i].x - dx * t, ey = y - l[i].y - dy * t, r = l[i].r + (l[i + 1].r - l[i].r) * t;
        const float d = std::sqrt(ex * ex + ey * ey) - r;
        if (d < out.d)
            out = {d, r, lengths[i] + std::sqrt(len2) * t, (dx * ey - dy * ex) / std::sqrt(len2) / std::max(0.1f, r)};
    }
    return out;
}

float meld(float a, float b, float k) { // the lower of two, rounded where they meet
    if (k <= 0) return std::min(a, b);
    const float h = std::max(0.0f, k - std::fabs(a - b)) / k;
    return std::min(a, b) - h * h * k * 0.25f;
}

} // namespace

Limb smooth(const Limb& t, int steps) {
    const int n = static_cast<int>(t.size());
    if (n < 3) return t;
    Limb out;
    const auto at = [&](int i) { return t[static_cast<std::size_t>(std::clamp(i, 0, n - 1))]; };
    for (int i = 0; i + 1 < n; ++i) {
        const Dab a = at(i - 1), b = at(i), c = at(i + 1), d = at(i + 2);
        for (int s = 0; s < steps; ++s) {
            const float u = static_cast<float>(s) / static_cast<float>(steps), u2 = u * u, u3 = u2 * u;
            const auto mix = [&](float p, float q, float r, float v) {
                return 0.5f * (2 * q + (r - p) * u + (2 * p - 5 * q + 4 * r - v) * u2 + (3 * q - p - 3 * r + v) * u3);
            };
            out.push_back({mix(a.x, b.x, c.x, d.x), mix(a.y, b.y, c.y, d.y), std::max(0.02f, mix(a.r, b.r, c.r, d.r))});
        }
    }
    out.push_back(t.back());
    return out;
}

Creature::Creature(float w, float h, float scale, bool parchment, std::uint32_t seed)
    : outW_(std::max(1, static_cast<int>(std::ceil(w * scale)))),
      outH_(std::max(1, static_cast<int>(std::ceil(h * scale)))), w_(outW_ * kFine), h_(outH_ * kFine),
      k_(scale * kFine), parchment_(parchment), seed_(seed),
      rgba_(static_cast<std::size_t>(w_) * static_cast<std::size_t>(h_) * 4, 0.0f) {}

void Creature::lay(std::size_t i, Rgb c, float a) {
    if (a <= 0) return;
    float* p = &rgba_[i * 4];
    p[0] += (c.r - p[0]) * a;
    p[1] += (c.g - p[1]) * a;
    p[2] += (c.b - p[2]) * a;
    p[3] += (1 - p[3]) * a;
}

Creature::Rgb Creature::tone(const Hide& h, std::uint32_t color, float v) const {
    Rgb c{static_cast<float>(color >> 16 & 255) / 255, static_cast<float>(color >> 8 & 255) / 255,
          static_cast<float>(color & 255) / 255};
    v *= h.dim;
    const auto mix = [](Rgb a, Rgb b, float t) {
        return Rgb{a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t};
    };
    if (parchment_) { // tan, with a wash of the main color
        const float g = c.r * 0.3f + c.g * 0.59f + c.b * 0.11f;
        const Rgb tan = mix({0.66f, 0.48f, 0.28f}, {0.90f, 0.78f, 0.54f}, std::clamp(0.45f + g * 0.7f, 0.0f, 1.0f));
        c = h.main ? mix(tan, c, 0.30f) : tan;
    }
    const float g = c.r * 0.3f + c.g * 0.59f + c.b * 0.11f;
    c = mix(c, {g * 1.06f, g, g * 0.88f}, 0.16f); // earthy
    // Shade turns deeper and richer, light turns warm and pale.
    if (v < 1) {
        const float t = std::clamp(1 - v, 0.0f, 1.0f);
        const Rgb deep =
            parchment_ ? Rgb{c.r * 0.50f, c.g * 0.38f, c.b * 0.30f} : Rgb{c.r * 0.40f, c.g * 0.26f, c.b * 0.34f};
        return mix(c, deep, std::min(1.0f, t * 1.35f));
    }
    return mix(
        c,
        {std::min(1.0f, c.r * 1.25f + 0.22f), std::min(1.0f, c.g * 1.25f + 0.20f), std::min(1.0f, c.b * 1.15f + 0.12f)},
        std::min(1.0f, (v - 1) * 1.5f));
}

Creature::Rgb Creature::line(const Hide& h) const {
    if (parchment_) return {0.36f, 0.20f, 0.10f};
    const std::uint32_t c = h.pen ? h.pen : h.color;
    if (h.pen)
        return {static_cast<float>(c >> 16 & 255) / 255, static_cast<float>(c >> 8 & 255) / 255,
                static_cast<float>(c & 255) / 255};
    return {0.10f + static_cast<float>(c >> 16 & 255) / 255 * 0.22f,
            0.05f + static_cast<float>(c >> 8 & 255) / 255 * 0.17f, 0.05f + static_cast<float>(c & 255) / 255 * 0.17f};
}

void Creature::flesh(const std::vector<Limb>& given, float melt, const Hide& hide, const std::vector<Dab>& roots) {
    std::vector<Limb> limbs;
    std::vector<std::vector<float>> lengths;
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    for (const Limb& g : given) {
        limbs.push_back(smooth(g));
        std::vector<float> l{0};
        for (std::size_t i = 0; i + 1 < limbs.back().size(); ++i)
            l.push_back(l.back() + std::hypot(limbs.back()[i + 1].x - limbs.back()[i].x,
                                              limbs.back()[i + 1].y - limbs.back()[i].y));
        lengths.push_back(std::move(l));
        for (const Dab& d : limbs.back()) {
            x0 = std::min(x0, d.x - d.r), y0 = std::min(y0, d.y - d.r);
            x1 = std::max(x1, d.x + d.r), y1 = std::max(y1, d.y + d.r);
        }
    }
    const int ax = std::clamp(static_cast<int>((x0 - 4) * k_), 0, w_),
              ay = std::clamp(static_cast<int>((y0 - 4) * k_), 0, h_),
              bx = std::clamp(static_cast<int>((x1 + 4) * k_), 0, w_),
              by = std::clamp(static_cast<int>((y1 + 4) * k_), 0, h_);
    const int pw = bx - ax, ph = by - ay;
    if (pw < 3 || ph < 3) return;
    const auto at = [&](int x, int y) {
        return static_cast<std::size_t>(y) * static_cast<std::size_t>(pw) + static_cast<std::size_t>(x);
    };
    std::vector<float> edge(at(0, ph)), high(edge.size());
    std::vector<Near> first(edge.size());
    // For each patch of the picture, only the pieces of a limb that can be nearest there.
    constexpr int kPatch = 24;
    const int across = pw / kPatch + 1;
    std::vector<std::vector<std::size_t>> close(static_cast<std::size_t>(across * (ph / kPatch + 1)) * limbs.size());
    std::vector<char> used(close.size() / limbs.size(), 0); // the rest is empty
    for (std::size_t p = 0; p < close.size(); ++p) {
        const std::size_t limb = p % limbs.size();
        const int patch = static_cast<int>(p / limbs.size()), column = patch % across, row = patch / across,
                  half = kPatch / 2;
        const float cx = static_cast<float>(column * kPatch + half + ax) / k_,
                    cy = static_cast<float>(row * kPatch + half + ay) / k_;
        const Limb& l = limbs[limb];
        std::vector<float> far;
        for (std::size_t i = 0; i + 1 < l.size(); ++i) far.push_back(nearest({l[i], l[i + 1]}, {0, 0}, cx, cy).d);
        const float mid = *std::min_element(far.begin(), far.end());
        if (mid < 6 + static_cast<float>(kPatch) / k_ + melt) used[static_cast<std::size_t>(patch)] = 1;
        const float least = mid + static_cast<float>(kPatch) * 1.5f / k_ + 1;
        for (std::size_t i = 0; i < far.size(); ++i)
            if (far[i] <= least) close[p].push_back(i);
    }
    for (int y = 0; y < ph; ++y)
        for (int x = 0; x < pw; ++x) {
            std::size_t patch = static_cast<std::size_t>(y / kPatch) * static_cast<std::size_t>(across) +
                                static_cast<std::size_t>(x / kPatch);
            edge[at(x, y)] = 1e3f;
            if (!used[patch]) continue;
            patch *= limbs.size();
            float ux = static_cast<float>(x + ax) / k_, uy = static_cast<float>(y + ay) / k_;
            ux += (paint::noise(seed_ + 1, ux / 2.5f, uy / 2.5f) - 0.5f) * 0.42f; // a hand's wobble
            uy += (paint::noise(seed_ + 2, ux / 2.5f, uy / 2.5f) - 0.5f) * 0.42f;
            float d = 1e9f, h = 0;
            for (std::size_t i = 0; i < limbs.size(); ++i) {
                const Near n = nearest(limbs[i], lengths[i], ux, uy, &close[patch + i]);
                if (i == 0) first[at(x, y)] = n;
                const float in = std::clamp(-n.d / std::max(0.1f, n.r), 0.0f, 1.0f);
                const float up = n.r * std::sqrt(std::max(0.0f, 1 - (1 - in) * (1 - in)));
                h = i ? -meld(-h, -up, melt * 0.9f) : up;
                d = i ? meld(d, n.d, melt) : n.d;
            }
            edge[at(x, y)] = d;
            high[at(x, y)] = h;
        }
    // Rounder still: the heights smoothed a little.
    const int soft = std::max(1, static_cast<int>(k_ * 0.35f));
    std::vector<float> tmp(high.size());
    for (int pass = 0; pass < 2; ++pass) {
        for (int y = 0; y < ph; ++y)
            for (int x = 0; x < pw; ++x) {
                float s = 0;
                for (int j = -soft; j <= soft; ++j) s += high[at(std::clamp(x + j, 0, pw - 1), y)];
                tmp[at(x, y)] = s / static_cast<float>(2 * soft + 1);
            }
        for (int y = 0; y < ph; ++y)
            for (int x = 0; x < pw; ++x) {
                float s = 0;
                for (int j = -soft; j <= soft; ++j) s += tmp[at(x, std::clamp(y + j, 0, ph - 1))];
                high[at(x, y)] = s / static_cast<float>(2 * soft + 1);
            }
    }
    const Rgb pen = line(hide);
    for (int y = 1; y + 1 < ph; ++y)
        for (int x = 1; x + 1 < pw; ++x) {
            const std::size_t i = at(x, y), o = static_cast<std::size_t>(y + ay) * static_cast<std::size_t>(w_) +
                                                static_cast<std::size_t>(x + ax);
            const float ux = static_cast<float>(x + ax) / k_, uy = static_cast<float>(y + ay) / k_, d = edge[i];
            if (d > 5) continue;
            float keep = 1; // 0 where it grows out of the body
            for (const Dab& r : roots)
                keep = std::min(keep, ease(r.r * 0.55f, r.r * 1.15f, std::hypot(ux - r.x, uy - r.y)));
            if (d > 0 && rgba_[o * 4 + 3] > 0) { // its shade on what lies behind
                const int sx = std::max(0, x - static_cast<int>(k_ * 0.7f)),
                          sy = std::max(0, y - static_cast<int>(k_ * 1.0f));
                const float s = 0.42f * keep * (1 - ease(-0.6f, 2.6f, edge[at(sx, sy)])), a = rgba_[o * 4 + 3];
                lay(o, {pen.r * a, pen.g * a, pen.b * a}, 0);
                for (std::size_t c = 0; c < 3; ++c) {
                    const float ink = c == 0 ? pen.r : c == 1 ? pen.g : pen.b;
                    rgba_[o * 4 + c] += (ink * a - rgba_[o * 4 + c]) * s;
                }
            }
            const float inside = std::clamp(0.5f - d * k_, 0.0f, 1.0f);
            if (inside > 0) {
                const float nx = (high[at(x - 1, y)] - high[at(x + 1, y)]) * k_ * 0.5f,
                            ny = (high[at(x, y - 1)] - high[at(x, y + 1)]) * k_ * 0.5f;
                const float l = 1 / std::sqrt(nx * nx + ny * ny + 1), lit = (-0.42f * nx - 0.66f * ny + 0.62f) * l;
                // Hollows between muscles gather shade.
                const int q = std::max(1, static_cast<int>(k_ * 0.8f));
                const float hollow = (high[at(std::max(0, x - q), y)] + high[at(std::min(pw - 1, x + q), y)] +
                                      high[at(x, std::max(0, y - q))] + high[at(x, std::min(ph - 1, y + q))]) /
                                         4 -
                                     high[i];
                const Near& n = first[i];
                float v = 0.60f + 0.62f * lit;
                v -= std::clamp(hollow * 1.1f, 0.0f, 0.3f);
                v -= 0.16f * (1 - ease(0, 1.3f, -d)); // darker towards the edge
                v += (paint::fbm(seed_ + 11, ux / 5, uy / 5) - 0.5f) * 0.22f +
                     (paint::fbm(seed_ + 12, ux / 0.9f, uy / 0.9f) - 0.5f) * (0.16f + hide.hair * 0.3f);
                Rgb c = tone(hide, hide.color, v);
                if (hide.other) {
                    const float t = ease(hide.from, hide.to,
                                         n.along / std::max(0.1f, lengths[0].back()) +
                                             (paint::fbm(seed_ + 16, ux / 7, uy / 7) - 0.5f) * 0.2f);
                    const Rgb o2 = tone(hide, hide.other, v);
                    c = {c.r + (o2.r - c.r) * t, c.g + (o2.g - c.g) * t, c.b + (o2.b - c.b) * t};
                }
                if (hide.belly) {
                    const float b =
                        ease(0.18f, 0.42f, n.side + (paint::noise(seed_ + 13, n.along / 1.5f, 0) - 0.5f) * 0.14f) *
                        ease(1.1f, 1.8f, n.r);
                    const float plate = n.along / 2.1f - std::floor(n.along / 2.1f);
                    const Rgb pale = tone({hide.belly, false, 0, hide.dim, 1, 0}, hide.belly,
                                          v + 0.08f + 0.10f * plate - 0.3f * ease(0.84f, 0.97f, plate));
                    c = {c.r + (pale.r - c.r) * b, c.g + (pale.g - c.g) * b, c.b + (pale.b - c.b) * b};
                }
                if (hide.hair > 0 && n.r > 1.6f) { // scales: rows of small arcs that come and go
                    const float su = ux * 0.8f + uy * 0.25f, sv = uy * 0.9f - ux * 0.12f, row = std::floor(sv);
                    const float fu = su + 0.5f * static_cast<float>(static_cast<int>(row) & 1),
                                cu = fu - std::floor(fu) - 0.5f, cv = sv - row;
                    const float arc = std::fabs(cv - 0.85f + cu * cu * 2.4f);
                    const float show =
                        ease(0.50f, 0.66f, paint::fbm(seed_ + 15, ux / 6, uy / 6)) * ease(1.0f, 2.2f, -d);
                    const float mark = hide.hair * show * 0.7f * (1 - ease(0.05f, 0.2f, arc));
                    c = {c.r + (pen.r - c.r) * mark, c.g + (pen.g - c.g) * mark, c.b + (pen.b - c.b) * mark};
                }
                lay(o, c, inside * keep);
            }
            if (hide.line > 0) {
                // Thin, uneven, heavier underneath and on the right.
                const float ny = edge[at(x, y + 1)] - edge[at(x, y - 1)], nx = edge[at(x + 1, y)] - edge[at(x - 1, y)];
                const float under = std::clamp((ny * 0.8f + nx * 0.5f) * k_ * 0.5f, -1.0f, 1.0f);
                const float wide =
                    hide.line * (0.27f + 0.11f * under) * (0.65f + 0.7f * paint::noise(seed_ + 14, ux / 3, uy / 3));
                lay(o, pen, keep * std::clamp((wide - std::fabs(d)) * k_ + 0.5f, 0.0f, 1.0f) * 0.94f);
                if (d > 0 && rgba_[o * 4 + 3] < 0.99f)
                    lay(o, pen, 0.34f * keep * (1 - ease(0, 1.5f, d)) * (1 - rgba_[o * 4 + 3])); // a soft edge
            }
        }
}

void Creature::sink(const Dab& at) {
    const int x0 = std::max(0, static_cast<int>((at.x - at.r) * k_)),
              x1 = std::min(w_, static_cast<int>((at.x + at.r) * k_)), y0 = std::max(0, static_cast<int>(at.y * k_));
    for (int y = y0; y < h_; ++y)
        for (int x = x0; x < x1; ++x) {
            const float ux = static_cast<float>(x) / k_, uy = static_cast<float>(y) / k_, t = (ux - at.x) / at.r;
            const float in = uy - at.y - at.r * 0.26f * std::sqrt(std::max(0.0f, 1 - t * t)) -
                             (paint::noise(seed_ + 31, ux / 1.5f, 0) - 0.5f) * 0.5f;
            if (in < 0) continue;
            const float keep = 1 - ease(0, 0.3f, in) * (1 - 0.3f * (1 - ease(0, 6, in)));
            const std::size_t o =
                static_cast<std::size_t>(y) * static_cast<std::size_t>(w_) + static_cast<std::size_t>(x);
            for (std::size_t c = 0; c < 4; ++c) rgba_[o * 4 + c] *= keep;
        }
}

void Creature::web(const Limb& a, const Limb& b, float cut, const Hide& hide) {
    static constexpr int kAlong = 30, kAcross = 24;
    const auto point = [](const Limb& l, float t) {
        const float q = std::clamp(t, 0.0f, 1.0f) * static_cast<float>(l.size() - 1);
        const std::size_t i = std::min(static_cast<std::size_t>(q), l.size() - 2);
        const float f = q - static_cast<float>(i);
        return Dab{l[i].x + (l[i + 1].x - l[i].x) * f, l[i].y + (l[i + 1].y - l[i].y) * f, 0};
    };
    const Limb la = smooth(a), lb = smooth(b);
    std::vector<Dab> grid; // r: unused
    for (int i = 0; i <= kAlong; ++i)
        for (int j = 0; j <= kAcross; ++j) {
            const float t = static_cast<float>(i) / kAlong, q = static_cast<float>(j) / kAcross;
            const float s = t * (1 - cut * std::pow(std::max(0.0f, 4 * q * (1 - q)), 0.75f));
            const Dab p = point(la, s), r = point(lb, s);
            grid.push_back({p.x + (r.x - p.x) * q, p.y + (r.y - p.y) * q, 0});
        }
    std::vector<char> done(static_cast<std::size_t>(w_) * static_cast<std::size_t>(h_), 0);
    const auto fill = [&](const Dab* p, const float(*uv)[2]) {
        const float area = (p[1].x - p[0].x) * (p[2].y - p[0].y) - (p[2].x - p[0].x) * (p[1].y - p[0].y);
        if (std::fabs(area) < 1e-6f) return;
        const int x0 = std::max(0, static_cast<int>(std::min({p[0].x, p[1].x, p[2].x}) * k_) - 1),
                  x1 = std::min(w_ - 1, static_cast<int>(std::max({p[0].x, p[1].x, p[2].x}) * k_) + 1),
                  y0 = std::max(0, static_cast<int>(std::min({p[0].y, p[1].y, p[2].y}) * k_) - 1),
                  y1 = std::min(h_ - 1, static_cast<int>(std::max({p[0].y, p[1].y, p[2].y}) * k_) + 1);
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) {
                const float ux = (static_cast<float>(x) + 0.5f) / k_, uy = (static_cast<float>(y) + 0.5f) / k_;
                const float f = ((p[1].x - ux) * (p[2].y - uy) - (p[2].x - ux) * (p[1].y - uy)) / area,
                            g = ((p[2].x - ux) * (p[0].y - uy) - (p[0].x - ux) * (p[2].y - uy)) / area, h = 1 - f - g;
                if (f < -0.001f || g < -0.001f || h < -0.001f) continue;
                const std::size_t o =
                    static_cast<std::size_t>(y) * static_cast<std::size_t>(w_) + static_cast<std::size_t>(x);
                if (done[o]) continue;
                done[o] = 1;
                const float t = uv[0][0] * f + uv[1][0] * g + uv[2][0] * h,
                            q = uv[0][1] * f + uv[1][1] * g + uv[2][1] * h;
                // Hung between the bones: light on the side that faces it, folds running out from the wrist.
                float v = 0.98f + 0.30f * std::sin((q - 0.08f) * 6.2831853f) * (0.35f + 0.65f * t) -
                          0.20f * (1 - ease(0, 0.12f, q)) - 0.10f * ease(0.9f, 1, q);
                v -= 0.30f * (1 - ease(0, 0.45f, t));
                v += 0.12f * ease(0.7f, 1, t);
                v += (paint::fbm(seed_ + 21, q * 7, t * 1.6f) - 0.5f) * 0.42f * (0.4f + 0.6f * t) +
                     (paint::fbm(seed_ + 22, ux / 1.1f, uy / 1.1f) - 0.5f) * 0.16f;
                lay(o, tone(hide, hide.color, v), 1);
            }
    };
    for (int i = 0; i < kAlong; ++i)
        for (int j = 0; j < kAcross; ++j) {
            const auto g = [&](int m, int n) {
                return grid[static_cast<std::size_t>(m) * (kAcross + 1) + static_cast<std::size_t>(n)];
            };
            const auto t = [](int m) { return static_cast<float>(m) / kAlong; };
            const auto q = [](int n) { return static_cast<float>(n) / kAcross; };
            const Dab p[3] = {g(i, j), g(i, j + 1), g(i + 1, j + 1)}, r[3] = {g(i, j), g(i + 1, j + 1), g(i + 1, j)};
            const float pu[3][2] = {{t(i), q(j)}, {t(i), q(j + 1)}, {t(i + 1), q(j + 1)}},
                        ru[3][2] = {{t(i), q(j)}, {t(i + 1), q(j + 1)}, {t(i + 1), q(j)}};
            fill(p, pu);
            fill(r, ru);
        }
    // Its free edge, and a few folds.
    Limb rim;
    for (int j = 0; j <= kAcross; ++j) {
        Dab d = grid[static_cast<std::size_t>(kAlong) * (kAcross + 1) + static_cast<std::size_t>(j)];
        d.r = 0.26f * hide.line;
        rim.push_back(d);
    }
    if (hide.line > 0) ink(rim, hide);
    for (int f = 0; f < 3 && hide.line > 0; ++f) {
        const int j = 5 + f * 7;
        Limb fold;
        for (int i = 12 - 2 * f; i <= kAlong; ++i) {
            Dab d = grid[static_cast<std::size_t>(i) * (kAcross + 1) + static_cast<std::size_t>(j)];
            d.r = 0.13f * (static_cast<float>(i) / kAlong);
            fold.push_back(d);
        }
        ink(fold, hide, 0.55f);
    }
}

void Creature::ink(const Limb& given, const Hide& hide, float strength) {
    const Limb l = smooth(given, 6);
    std::vector<float> lengths(l.size(), 0.0f);
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    for (const Dab& d : l)
        x0 = std::min(x0, d.x - d.r), y0 = std::min(y0, d.y - d.r), x1 = std::max(x1, d.x + d.r),
        y1 = std::max(y1, d.y + d.r);
    const Rgb pen = line(hide);
    for (int y = std::max(0, static_cast<int>(y0 * k_) - 2); y < std::min(h_, static_cast<int>(y1 * k_) + 3); ++y)
        for (int x = std::max(0, static_cast<int>(x0 * k_) - 2); x < std::min(w_, static_cast<int>(x1 * k_) + 3); ++x) {
            const float ux = static_cast<float>(x) / k_, uy = static_cast<float>(y) / k_;
            const float d = nearest(l, lengths, ux, uy).d;
            lay(static_cast<std::size_t>(y) * static_cast<std::size_t>(w_) + static_cast<std::size_t>(x), pen,
                strength * std::clamp(0.5f - d * k_, 0.0f, 1.0f));
        }
}

Model::Picture Creature::finish() const {
    Model::Picture out;
    out.w = outW_;
    out.h = outH_;
    out.rgba.assign(static_cast<std::size_t>(outW_) * static_cast<std::size_t>(outH_) * 4, 0);
    for (int y = 0; y < outH_; ++y)
        for (int x = 0; x < outW_; ++x) {
            float s[4] = {};
            for (int j = 0; j < kFine; ++j)
                for (int i = 0; i < kFine; ++i)
                    for (std::size_t c = 0; c < 4; ++c)
                        s[c] += rgba_[(static_cast<std::size_t>(y * kFine + j) * static_cast<std::size_t>(w_) +
                                       static_cast<std::size_t>(x * kFine + i)) *
                                          4 +
                                      c];
            if (s[3] <= 0.001f) continue;
            std::uint8_t* p = &out.rgba[(static_cast<std::size_t>(y) * static_cast<std::size_t>(outW_) +
                                         static_cast<std::size_t>(x)) *
                                        4];
            for (std::size_t c = 0; c < 3; ++c)
                p[c] = static_cast<std::uint8_t>(std::clamp(s[c] / s[3] * 255 + 0.5f, 0.0f, 255.0f));
            p[3] = static_cast<std::uint8_t>(std::clamp(s[3] / (kFine * kFine) * 255 + 0.5f, 0.0f, 255.0f));
        }
    return out;
}

} // namespace dnd::stamps
