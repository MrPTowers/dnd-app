#include "core/stamp_pen.h"

#include <algorithm>
#include <cmath>

namespace dnd::stamps {

namespace {
constexpr std::uint32_t kPaper = 0xe9ddb4, kInk = 0x3a2c20;
} // namespace

Path curve(const Path& t, bool closed) {
    const int n = static_cast<int>(t.size());
    if (n < 3) return t;
    Path out;
    const auto at = [&](int i) {
        return t[static_cast<std::size_t>(closed ? (i % n + n) % n : std::clamp(i, 0, n - 1))];
    };
    for (int i = 0; i < (closed ? n : n - 1); ++i) {
        const P a = at(i - 1), b = at(i), c = at(i + 1), d = at(i + 2);
        for (int s = 0; s < 10; ++s) {
            const float u = static_cast<float>(s) / 10, u2 = u * u, u3 = u2 * u;
            const auto mix = [&](float p, float q, float r, float v) {
                return 0.5f * (2 * q + (r - p) * u + (2 * p - 5 * q + 4 * r - v) * u2 + (3 * q - p - 3 * r + v) * u3);
            };
            out.push_back({mix(a.x, b.x, c.x, d.x), mix(a.y, b.y, c.y, d.y)});
        }
    }
    if (!closed) out.push_back(t.back());
    return out;
}

Path box(float x, float y, float w, float h) { return {{x, y}, {x + w, y}, {x + w, y + h}, {x, y + h}}; }

Path oval(float x, float y, float rx, float ry) {
    Path out;
    for (int i = 0; i < 40; ++i) {
        const float a = static_cast<float>(i) * 0.15707963f;
        out.push_back({x + rx * std::cos(a), y + ry * std::sin(a)});
    }
    return out;
}

Path operator+(Path a, const Path& b) {
    a.insert(a.end(), b.begin(), b.end());
    return a;
}

Path reversed(Path p) {
    std::reverse(p.begin(), p.end());
    return p;
}

Path mirrored(Path p, float x) {
    for (P& q : p) q.x = 2 * x - q.x;
    return p;
}

Path moved(Path p, float dx, float dy, float scale) {
    for (P& q : p) q = {q.x * scale + dx, q.y * scale + dy};
    return p;
}

Path ribbon(const Path& along, float from, float to) {
    Path a, b;
    for (std::size_t i = 0; i < along.size(); ++i) {
        const P p = along[i ? i - 1 : 0], q = along[std::min(i + 1, along.size() - 1)];
        const float l = std::max(0.01f, std::hypot(q.x - p.x, q.y - p.y));
        const float w = (from + (to - from) * static_cast<float>(i) / static_cast<float>(along.size() - 1)) / 2;
        const float nx = (q.y - p.y) / l * w, ny = (p.x - q.x) / l * w;
        a.push_back({along[i].x + nx, along[i].y + ny});
        b.push_back({along[i].x - nx, along[i].y - ny});
    }
    return a + reversed(std::move(b));
}

Pen::Pen(float w, float h, float scale, bool ink, std::uint32_t seed)
    : outW_(std::max(1, static_cast<int>(std::ceil(w * scale)))),
      outH_(std::max(1, static_cast<int>(std::ceil(h * scale)))), w_(outW_ * kFine), h_(outH_ * kFine),
      k_(scale * kFine), ink_(ink), seed_(seed),
      rgba_(static_cast<std::size_t>(w_) * static_cast<std::size_t>(h_) * 4, 0.0f),
      clip_(static_cast<std::size_t>(w_) * static_cast<std::size_t>(h_), 1.0f) {}

void Pen::lay(std::size_t i, std::uint32_t color, float a) {
    if (a <= 0) return;
    float* p = &rgba_[i * 4];
    p[0] += (static_cast<float>(color >> 16 & 255) * a) - p[0] * a;
    p[1] += (static_cast<float>(color >> 8 & 255) * a) - p[1] * a;
    p[2] += (static_cast<float>(color & 255) * a) - p[2] * a;
    p[3] += a - p[3] * a;
}

Pen::Span Pen::cover(const Path& p, Mask& out) const {
    out.assign(clip_.size(), 0.0f);
    if (p.size() < 3) return {};
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    for (const P& q : p) {
        x0 = std::min(x0, q.x * k_);
        x1 = std::max(x1, q.x * k_);
        y0 = std::min(y0, q.y * k_);
        y1 = std::max(y1, q.y * k_);
    }
    Span s{std::clamp(static_cast<int>(x0), 0, w_), std::clamp(static_cast<int>(y0), 0, h_),
           std::clamp(static_cast<int>(x1) + 1, 0, w_), std::clamp(static_cast<int>(y1) + 1, 0, h_)};
    std::vector<std::pair<float, int>> cross;
    for (int y = s.y0; y < s.y1; ++y) {
        const float cy = static_cast<float>(y) + 0.5f;
        cross.clear();
        for (std::size_t i = 0; i < p.size(); ++i) {
            const P a = p[i], b = p[(i + 1) % p.size()];
            const float ay = a.y * k_, by = b.y * k_;
            if ((ay <= cy) == (by <= cy)) continue;
            cross.emplace_back((a.x + (b.x - a.x) * (cy - ay) / (by - ay)) * k_, ay < by ? 1 : -1);
        }
        std::sort(cross.begin(), cross.end());
        int wind = 0;
        for (std::size_t i = 0; i + 1 < cross.size(); ++i) {
            wind += cross[i].second;
            if (wind == 0) continue;
            const float l = std::max(0.0f, cross[i].first), r = std::min(static_cast<float>(w_), cross[i + 1].first);
            for (int x = static_cast<int>(l); static_cast<float>(x) < r; ++x) {
                const auto fx = static_cast<float>(x);
                float& m =
                    out[static_cast<std::size_t>(y) * static_cast<std::size_t>(w_) + static_cast<std::size_t>(x)];
                m = std::min(1.0f, m + std::min(fx + 1, r) - std::max(fx, l));
            }
        }
    }
    return s;
}

#define EACH_IN(s)                                                                                                     \
    for (int y = (s).y0; y < (s).y1; ++y)                                                                              \
        for (std::size_t x = static_cast<std::size_t>((s).x0),                                                         \
                         i = static_cast<std::size_t>(y) * static_cast<std::size_t>(w_) + x;                           \
             x < static_cast<std::size_t>((s).x1); ++x, ++i)

void Pen::shape(const Path& p, std::uint32_t color, float outline, bool main) {
    Mask m;
    const Span s = cover(p, m);
    EACH_IN(s) lay(i, ink_ ? kPaper : color, m[i]);
    if (ink_ && main) EACH_IN(s) lay(i, color, m[i] * wash);
    clip_ = std::move(m);
    if (outline <= 0 || p.empty()) return;
    Path closed = p;
    closed.push_back(p.front());
    line(closed, outline);
}

void Pen::hole(const Path& p) {
    Mask m;
    const Span s = cover(p, m);
    EACH_IN(s) lay(i, ink_ ? kInk : 0x33281f, m[i]);
}

void Pen::inside(const Path& p) {
    Mask m;
    cover(p, m);
    clip_ = std::move(m);
}

void Pen::shade(const Path& p, float amount) {
    Mask m;
    const Span s = cover(p, m);
    if (!ink_) {
        EACH_IN(s) lay(i, 0x1d1626, m[i] * clip_[i] * amount * std::min(1.0f, rgba_[i * 4 + 3]));
        return;
    }
    // Slanted strokes, closer together where it's darker.
    const float gap = std::max(1.5f, 2.9f - amount * 2) * k_, wide = 0.30f * k_;
    EACH_IN(s) {
        const float a = m[i] * clip_[i];
        if (a <= 0) continue;
        const auto fx = static_cast<float>(x), fy = static_cast<float>(y);
        const float wobble = paint::noise(seed_ + 5, fx / k_ / 6, fy / k_ / 6) * k_ * 1.2f;
        float d = std::fmod(fx + fy * 0.45f + wobble, gap);
        d = std::min(d, gap - d);
        lay(i, kInk, a * std::clamp(wide - d + 0.5f, 0.0f, 1.0f) * 0.9f);
    }
}

void Pen::light(const Path& p, float amount) {
    if (ink_) return;
    Mask m;
    const Span s = cover(p, m);
    EACH_IN(s) lay(i, 0xfff3cf, m[i] * clip_[i] * amount * std::min(1.0f, rgba_[i * 4 + 3]));
}

void Pen::tone(const Path& p, std::uint32_t color, float amount, bool main) {
    if (ink_ && !main) return;
    if (ink_) amount *= wash;
    Mask m;
    const Span s = cover(p, m);
    EACH_IN(s) lay(i, color, m[i] * clip_[i] * amount);
}

void Pen::grain(float amount, float size) {
    if (ink_) return;
    const Span all{0, 0, w_, h_};
    EACH_IN(all) {
        if (clip_[i] <= 0) continue;
        const float n =
            paint::fbm(seed_ + 9, static_cast<float>(x) / k_ / size, static_cast<float>(y) / k_ / size) * 2 - 1;
        lay(i, n < 0 ? 0x1d1626 : 0xfff3cf, clip_[i] * std::fabs(n) * amount);
    }
}

void Pen::fade(float y0, float y1, float amount) {
    if (ink_) return;
    const Span all{0, 0, w_, h_};
    EACH_IN(all) {
        if (clip_[i] <= 0) continue;
        const float t = std::clamp((static_cast<float>(y) / k_ - y0) / (y1 - y0), 0.0f, 1.0f);
        lay(i, 0x1d1626, clip_[i] * t * amount);
    }
}

void Pen::line(const Path& p, float width, std::uint32_t color, float taper, bool clipped) {
    if (p.size() < 2) return;
    float whole = 0;
    for (std::size_t i = 0; i + 1 < p.size(); ++i) whole += std::hypot(p[i + 1].x - p[i].x, p[i + 1].y - p[i].y);
    if (whole <= 0) return;
    // Coverage first, so that a line's own pieces don't darken each other.
    Mask m(clip_.size(), 0.0f);
    Span s{w_, h_, 0, 0};
    float gone = 0;
    for (std::size_t j = 0; j + 1 < p.size(); ++j) {
        const float ax = p[j].x * k_, ay = p[j].y * k_, bx = p[j + 1].x * k_, by = p[j + 1].y * k_;
        const float len = std::hypot(bx - ax, by - ay), most = width * k_ * 0.5f + 1.5f;
        const Span q{std::clamp(static_cast<int>(std::min(ax, bx) - most), 0, w_),
                     std::clamp(static_cast<int>(std::min(ay, by) - most), 0, h_),
                     std::clamp(static_cast<int>(std::max(ax, bx) + most) + 1, 0, w_),
                     std::clamp(static_cast<int>(std::max(ay, by) + most) + 1, 0, h_)};
        s = {std::min(s.x0, q.x0), std::min(s.y0, q.y0), std::max(s.x1, q.x1), std::max(s.y1, q.y1)};
        EACH_IN(q) {
            const float px = static_cast<float>(x) + 0.5f - ax, py = static_cast<float>(y) + 0.5f - ay;
            const float t = len > 0 ? std::clamp((px * (bx - ax) + py * (by - ay)) / (len * len), 0.0f, 1.0f) : 0.0f;
            const float d = std::hypot(px - (bx - ax) * t, py - (by - ay) * t);
            const float along = (gone + len / k_ * t) / whole, end = std::min(along, 1 - along) * 2;
            // Uneven, like a real pen.
            const float hand = 0.86f + 0.28f * paint::noise(seed_ + 3, (gone + len / k_ * t) / 5, 0.5f);
            const float r = width * k_ * 0.5f * hand * (1 - taper + taper * std::min(1.0f, end * 1.6f));
            m[i] = std::max(m[i], std::clamp(r - d + 0.5f, 0.0f, 1.0f));
        }
        gone += len / k_;
    }
    EACH_IN(s) lay(i, ink_ ? kInk : color, m[i] * (clipped ? clip_[i] : 1.0f));
}

void Pen::shadow(float cx, float cy, float rx, float ry, float amount) {
    if (ink_) return;
    const Span all{0, 0, w_, h_};
    EACH_IN(all) {
        const float dx = (static_cast<float>(x) / k_ - cx) / rx, dy = (static_cast<float>(y) / k_ - cy) / ry;
        const float d = std::sqrt(dx * dx + dy * dy);
        if (d < 1) lay(i, 0x17130f, amount * std::min(1.0f, (1 - d) * 1.8f));
    }
}

void Pen::melt(float y0, float y1) {
    const Span all{0, std::clamp(static_cast<int>((y0 - 3) * k_), 0, h_), w_, h_};
    EACH_IN(all) {
        const float u = static_cast<float>(x) / k_, v = static_cast<float>(y) / k_;
        const float rough = (paint::fbm(seed_ + 21, u / 3, v / 3) - 0.5f) * (y1 - y0) * 1.2f;
        const float keep = std::clamp((y1 - v + rough) / (y1 - y0), 0.0f, 1.0f);
        for (std::size_t c = 0; c < 4; ++c) rgba_[i * 4 + c] *= keep;
    }
}

std::vector<std::uint8_t> Pen::finish() const {
    std::vector<std::uint8_t> out(static_cast<std::size_t>(outW_) * static_cast<std::size_t>(outH_) * 4);
    const std::size_t w = static_cast<std::size_t>(w_);
    for (std::size_t y = 0, o = 0; y < static_cast<std::size_t>(outH_); ++y)
        for (std::size_t x = 0; x < static_cast<std::size_t>(outW_); ++x, o += 4) {
            float sum[4] = {};
            for (std::size_t j = 0; j < kFine; ++j)
                for (std::size_t i = 0; i < kFine; ++i)
                    for (std::size_t c = 0; c < 4; ++c) sum[c] += rgba_[((y * kFine + j) * w + x * kFine + i) * 4 + c];
            if (sum[3] <= 0) continue;
            for (std::size_t c = 0; c < 3; ++c)
                out[o + c] = static_cast<std::uint8_t>(std::clamp(sum[c] / sum[3] + 0.5f, 0.0f, 255.0f));
            out[o + 3] = static_cast<std::uint8_t>(
                std::clamp(sum[3] / static_cast<float>(kFine * kFine) * 255 + 0.5f, 0.0f, 255.0f));
        }
    return out;
}

} // namespace dnd::stamps
