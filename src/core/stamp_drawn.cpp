#include "core/stamp_drawn.h"

#include "core/world_paint_piece.h"

#include <algorithm>
#include <cmath>

namespace dnd::stamps {

namespace {
struct Box {
    int x0, y0, x1, y1; // in fine spots
};
Box around(const Path& p, float k, float room, int w, int h) {
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    for (const Spot& s : p) {
        x0 = std::min(x0, s.x), x1 = std::max(x1, s.x);
        y0 = std::min(y0, s.y), y1 = std::max(y1, s.y);
    }
    const auto at = [&](float v, int most) { return std::clamp(static_cast<int>(std::floor(v * k)), 0, most); };
    return {at(x0 - room, w), at(y0 - room, h), std::min(w, at(x1 + room, w) + 1), std::min(h, at(y1 + room, h) + 1)};
}
} // namespace

Near nearest(const Path& line, float x, float y) {
    Near out;
    const auto parts = static_cast<float>(line.size() - 1);
    for (std::size_t i = 0; i + 1 < line.size(); ++i) {
        const Spot a = line[i], b = line[i + 1];
        const float dx = b.x - a.x, dy = b.y - a.y, all = dx * dx + dy * dy;
        const float t = all > 0 ? std::clamp(((x - a.x) * dx + (y - a.y) * dy) / all, 0.0f, 1.0f) : 0;
        const float far = std::hypot(x - a.x - dx * t, y - a.y - dy * t);
        if (far < out.far) out = {far, (static_cast<float>(i) + t) / parts};
    }
    return out;
}

Spot spotAlong(const Path& p, float t) {
    const float at = std::clamp(t, 0.0f, 1.0f) * static_cast<float>(p.size() - 1);
    const auto i = std::min(static_cast<std::size_t>(at), p.size() - 2);
    const float f = at - static_cast<float>(i);
    return {p[i].x + (p[i + 1].x - p[i].x) * f, p[i].y + (p[i + 1].y - p[i].y) * f};
}

PenColors penColors(std::uint32_t color, std::uint32_t light) {
    const Tone main = toneOf(color);
    return {mix(main, toneOf(light), 0.68f), main, lit(main, 0.6f), mix(lit(main, 0.46f), toneOf(0x1e1410), 0.22f)};
}

Drawn::Drawn(float wide, float tall, float scale, std::uint32_t seed, const Dress& dress)
    : k_(scale * kFine), w_(std::max(1, static_cast<int>(wide * scale)) * kFine),
      h_(std::max(1, static_cast<int>(tall * scale)) * kFine), seed_(seed), dress_(dress),
      rgba_(static_cast<std::size_t>(w_) * static_cast<std::size_t>(h_) * 4),
      cover_(static_cast<std::size_t>(w_) * static_cast<std::size_t>(h_)) {}

float Drawn::chance(int n) const { return paint::unitOf(paint::hashOf(seed_, n, 11)); }
float Drawn::speck(float x, float y, int n) const {
    return paint::unitOf(
        paint::hashOf(seed_ + static_cast<std::uint32_t>(n), paint::floorOf(x / 0.45f), paint::floorOf(y / 0.45f)));
}

void Drawn::lay(std::size_t at, Tone tone, float solid) {
    float* p = &rgba_[at * 4];
    const float rest = 1 - solid;
    if (onlyLight() && !shining_) tone = {0, 0, 0}; // it hides the light behind it
    p[0] = p[0] * rest + tone.r * solid;
    p[1] = p[1] * rest + tone.g * solid;
    p[2] = p[2] * rest + tone.b * solid;
    p[3] = p[3] * rest + solid;
}

void Drawn::scan(const Path& path, const std::function<void(int y, int from, int to)>& row) const {
    const Box b = around(path, k_, 0, w_, h_);
    std::vector<float> cuts;
    for (int y = b.y0; y < b.y1; ++y) {
        const float v = (static_cast<float>(y) + 0.5f) / k_;
        cuts.clear();
        for (std::size_t i = 0; i < path.size(); ++i) {
            const Spot a = path[i], c = path[(i + 1) % path.size()];
            if ((a.y <= v) != (c.y <= v)) cuts.push_back(a.x + (c.x - a.x) * (v - a.y) / (c.y - a.y));
        }
        std::sort(cuts.begin(), cuts.end());
        for (std::size_t i = 0; i + 1 < cuts.size(); i += 2) {
            const int from = std::max(b.x0, static_cast<int>(std::ceil(cuts[i] * k_ - 0.5f))),
                      to = std::min(b.x1, static_cast<int>(std::ceil(cuts[i + 1] * k_ - 0.5f)));
            if (from < to) row(y, from, to);
        }
    }
}

void Drawn::fill(const Path& path, const Brush& brush) {
    scan(path, [&](int y, int from, int to) {
        const float v = (static_cast<float>(y) + 0.5f) / k_;
        for (int x = from; x < to; ++x) {
            const Ink ink = brush((static_cast<float>(x) + 0.5f) / k_, v);
            if (ink.solid > 0)
                lay(static_cast<std::size_t>(y) * static_cast<std::size_t>(w_) + static_cast<std::size_t>(x), ink.tone,
                    std::min(1.0f, ink.solid));
        }
    });
}

void Drawn::shade(const std::vector<Path>& all, Tone tone, float strong) {
    for (const Path& p : all)
        scan(p, [&](int y, int from, int to) {
            const auto at = static_cast<std::ptrdiff_t>(static_cast<std::size_t>(y) * static_cast<std::size_t>(w_));
            std::fill(cover_.begin() + at + from, cover_.begin() + at + to, 1.0f);
        });
    for (std::size_t i = 0; i < cover_.size(); ++i) {
        if (cover_[i] > 0) lay(i, tone, strong);
        cover_[i] = 0;
    }
}

void Drawn::line(const Path& along, float width, Tone tone, float start, float end, float strong) {
    if (along.size() < 2) return;
    const Box all = around(along, k_, width, w_, h_);
    const auto parts = static_cast<float>(along.size() - 1);
    const auto at = [&](int x, int y) {
        return static_cast<std::size_t>(y) * static_cast<std::size_t>(w_) + static_cast<std::size_t>(x);
    };
    for (std::size_t i = 0; i + 1 < along.size(); ++i) {
        const Spot a = along[i], c = along[i + 1];
        const Box b = around({a, c}, k_, width, w_, h_);
        for (int y = b.y0; y < b.y1; ++y)
            for (int x = b.x0; x < b.x1; ++x) {
                const float u = (static_cast<float>(x) + 0.5f) / k_, v = (static_cast<float>(y) + 0.5f) / k_;
                const Near n = nearest({a, c}, u, v);
                const float t = (static_cast<float>(i) + n.along) / parts;
                // Full in the middle, thinner to its ends, and never quite even.
                float wide = t < 0.3f ? start + (1 - start) * ease(0, 0.3f, t) : 1 - (1 - end) * ease(0.3f, 1, t);
                wide *= width * 0.5f * (0.78f + 0.44f * paint::noise(seed_ + 5, u / 3.1f, v / 3.1f));
                // One thinner than a pixel is fainter instead.
                const float half = std::max(wide, 0.5f / k_), thin = std::min(1.0f, wide * k_ / 0.5f);
                float& cover = cover_[at(x, y)];
                cover = std::max(cover, std::clamp((half - n.far) * k_ + 0.5f, 0.0f, 1.0f) * thin);
            }
    }
    for (int y = all.y0; y < all.y1; ++y)
        for (int x = all.x0; x < all.x1; ++x) {
            float& cover = cover_[at(x, y)];
            if (cover > 0) lay(at(x, y), tone, cover * strong);
            cover = 0;
        }
}

Tone Drawn::weathered(Tone t, float up, float light, float x, float y) const {
    if (winter()) {
        const float lies = (paint::fbm(seed_ + 70, x / 2.4f, y / 2.4f) - 0.5f) * 0.55f;
        const Tone snow = mix(toneOf(0x9db2ce), toneOf(0xf8fafb), std::clamp(0.2f + 1.15f * light, 0.0f, 1.0f));
        return mix(t, snow, 0.96f * ease(0.36f, 0.56f, up + lies));
    }
    if (dress_.weather == Weather::Rain) { // wet: the sky shows in what faces it
        const float run = paint::fbm(seed_ + 71, x / 0.7f, y / 6);
        return mix(stamps::lit(t, 0.86f), toneOf(0xb9c6d0), ease(0.45f, 0.9f, up) * ease(0.5f, 0.66f, run) * 0.42f);
    }
    return t;
}

void Drawn::cap(const Path& edge, float width) {
    if (winter()) line(edge, width, toneOf(0xf0f4f8), 0.8f, 0.8f, 0.95f);
}

void Drawn::shine(const Path& around, Tone tone) {
    if (dress_.light != Model::Finish::Light::Shining) return;
    shining_ = true;
    fill(around, tone);
    shining_ = false;
}

void Drawn::pool(Spot at, float reach, Tone tone, float strong) {
    if (dress_.light != Model::Finish::Light::Falling) return;
    shining_ = true;
    const float tall = reach * 0.55f;
    fill({{at.x - reach, at.y - tall},
          {at.x + reach, at.y - tall},
          {at.x + reach, at.y + tall},
          {at.x - reach, at.y + tall}},
         [&](float x, float y) {
             return Ink{tone, strong * (1 - ease(0, 1, std::hypot((x - at.x) / reach, (y - at.y) / tall)))};
         });
    shining_ = false;
}

void Drawn::fade(const std::function<float(float, float)>& solid) {
    for (int y = 0; y < h_; ++y)
        for (int x = 0; x < w_; ++x) {
            float* p =
                &rgba_[(static_cast<std::size_t>(y) * static_cast<std::size_t>(w_) + static_cast<std::size_t>(x)) * 4];
            if (p[3] <= 0) continue;
            const float f =
                std::clamp(solid((static_cast<float>(x) + 0.5f) / k_, (static_cast<float>(y) + 0.5f) / k_), 0.0f, 1.0f);
            for (int c = 0; c < 4; ++c) p[c] *= f;
        }
}

Model::Picture Drawn::finish(bool parchment, std::uint32_t main) const {
    Model::Picture out;
    out.w = w_ / kFine, out.h = h_ / kFine;
    out.rgba.reserve(static_cast<std::size_t>(out.w) * static_cast<std::size_t>(out.h) * 4);
    const Tone own = toneOf(main);
    for (int y = 0; y < out.h; ++y)
        for (int x = 0; x < out.w; ++x) {
            float sum[4] = {};
            for (int s = 0; s < kFine * kFine; ++s) {
                const float* p =
                    &rgba_[(static_cast<std::size_t>(y * kFine + s / kFine) * static_cast<std::size_t>(w_) +
                            static_cast<std::size_t>(x * kFine + s % kFine)) *
                           4];
                for (int c = 0; c < 4; ++c) sum[c] += p[c];
            }
            const float f = sum[3] > 0 ? 1 / sum[3] : 0;
            Tone t{sum[0] * f, sum[1] * f, sum[2] * f};
            if (parchment && !onlyLight()) { // sepia, with a wash of the main color
                const float light = t.r * 0.3f + t.g * 0.59f + t.b * 0.11f;
                t = mix(mix(toneOf(0x3b2b1c), toneOf(0xf4e6c6), ease(0.06f, 0.82f, light)), own, 0.16f);
            }
            for (const float c : {t.r, t.g, t.b, sum[3] / (kFine * kFine)})
                out.rgba.push_back(static_cast<std::uint8_t>(std::lround(std::clamp(c, 0.0f, 1.0f) * 255)));
        }
    return out;
}

} // namespace dnd::stamps
