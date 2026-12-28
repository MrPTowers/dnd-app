#include "core/stamp_sheet.h"

#include "core/stamp_flat.h"
#include "core/world_paint_piece.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace dnd::stamps {

namespace {

float grayOf(Tone c) { return c.r * 0.3f + c.g * 0.59f + c.b * 0.11f; }

// The same paint as the other stamps have: earthy, or sepia with only the main color left in it.
Tone painted(Tone c, float value, bool main, bool parchment) {
    if (!parchment) {
        const Tone d = lit(c, value);
        return mix(d, {grayOf(d) * 1.04f, grayOf(d), grayOf(d) * 0.9f}, 0.18f);
    }
    const float g = std::clamp(std::pow(grayOf(c), 0.8f) * 1.08f * value, 0.0f, 1.0f);
    Tone s =
        g < 0.5f ? mix(toneOf(0x4b2c19), toneOf(0xa08a72), g * 2) : mix(toneOf(0xa08a72), toneOf(0xf0dfb8), g * 2 - 1);
    if (main) s = mix(s, lit(c, std::min(1.1f, 0.55f + g)), 0.32f); // washed over it
    return s;
}

} // namespace

Path circle(Spot c, float r, int sides) {
    Path p = arc(c, r, 0, 2 * kPi, sides);
    p.pop_back();
    return p;
}

Path arc(Spot c, float r, float from, float to, int steps) {
    Path p;
    for (int i = 0; i <= steps; ++i) {
        const float a = from + (to - from) * static_cast<float>(i) / static_cast<float>(steps);
        p.push_back({c.x + r * std::cos(a), c.y + r * std::sin(a)});
    }
    return p;
}

Path curve(const Path& through, int steps) {
    Line l;
    for (const Spot& s : through) l.push_back({s.x, s.y, 0});
    Path p;
    for (const V& v : bend(l, steps)) p.push_back({v.x, v.y});
    return p;
}

void Sheet::fill(const Path& around, std::uint32_t color, bool main, Shade shade) {
    Path closed = around;
    closed.push_back(around.front());
    marks_.push_back({byHand(closed), color, main, std::move(shade), 0, 0, 1});
}

void Sheet::line(const Path& along, float width, float taper, float strong) {
    marks_.push_back({byHand(along), 0, false, nullptr, width, taper, strong});
}

void Sheet::shape(const Path& around, std::uint32_t color, bool main, float width, Shade shade) {
    fill(around, color, main, std::move(shade));
    Path closed = around;
    closed.push_back(around.front());
    line(closed, width);
}

// In short steps that waver a little. The same spot always goes to the same place, so lines and shapes stay together.
Path Sheet::byHand(const Path& p) const {
    Path out;
    const auto add = [&](float x, float y) {
        out.push_back({x + (paint::fbm(seed_ + 1, x / 7, y / 7) - 0.5f) * 1.3f,
                       y + (paint::fbm(seed_ + 2, x / 7, y / 7) - 0.5f) * 1.3f});
    };
    for (std::size_t i = 0; i + 1 < p.size(); ++i) {
        const float dx = p[i + 1].x - p[i].x, dy = p[i + 1].y - p[i].y;
        const int n = std::max(1, static_cast<int>(std::hypot(dx, dy) / 1.5f));
        for (int k = 0; k < n; ++k) {
            const float t = static_cast<float>(k) / static_cast<float>(n);
            add(p[i].x + dx * t, p[i].y + dy * t);
        }
    }
    add(p.back().x, p.back().y);
    return out;
}

Model::Picture Sheet::draw(float scale, bool parchment) const {
    return draw(scale, parchment,
                {0, 0, std::max(1, static_cast<int>(w_ * scale)), std::max(1, static_cast<int>(h_ * scale))});
}

Model::Picture Sheet::draw(float scale, bool parchment, Part part) const {
    const float k = scale * kFine;
    const int w = part.w * kFine, h = part.h * kFine;
    const float ox = static_cast<float>(part.x * kFine), oy = static_cast<float>(part.y * kFine);
    std::vector<float> rgba(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4, 0.0f); // premultiplied
    const auto put = [&](int x, int y, Tone c, float a) {
        float* p = &rgba[(static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)) * 4];
        const float v[4] = {c.r * a, c.g * a, c.b * a, a};
        for (std::size_t i = 0; i < 4; ++i) p[i] = v[i] + p[i] * (1 - a);
    };
    const auto unitX = [&](float x) { return (x + ox) / k; };
    const auto unitY = [&](float y) { return (y + oy) / k; };
    const Tone ink = toneOf(parchment ? 0x4a2a17 : 0x23160f);
    std::vector<float> cover, crossings;
    for (const Mark& m : marks_) {
        float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
        for (const Spot& s : m.at) {
            x0 = std::min(x0, s.x * k - ox), x1 = std::max(x1, s.x * k - ox);
            y0 = std::min(y0, s.y * k - oy), y1 = std::max(y1, s.y * k - oy);
        }
        const float more = m.width * k + 2;
        const int fromX = std::max(0, static_cast<int>(std::floor(x0 - more))),
                  toX = std::min(w - 1, static_cast<int>(std::ceil(x1 + more))),
                  fromY = std::max(0, static_cast<int>(std::floor(y0 - more))),
                  toY = std::min(h - 1, static_cast<int>(std::ceil(y1 + more)));
        if (fromX > toX || fromY > toY) continue;
        if (m.width <= 0) {
            const Tone c = toneOf(m.color);
            for (int y = fromY; y <= toY; ++y) {
                const float at = static_cast<float>(y) + 0.5f + oy;
                crossings.clear();
                for (std::size_t i = 0; i + 1 < m.at.size(); ++i) {
                    const float a = m.at[i].y * k, b = m.at[i + 1].y * k;
                    if ((a <= at) != (b <= at))
                        crossings.push_back((m.at[i].x + (m.at[i + 1].x - m.at[i].x) * (at - a) / (b - a)) * k - ox);
                }
                std::sort(crossings.begin(), crossings.end());
                for (std::size_t i = 0; i + 1 < crossings.size(); i += 2)
                    for (int x = std::max(0, static_cast<int>(std::ceil(crossings[i] - 0.5f)));
                         x < w && static_cast<float>(x) + 0.5f < crossings[i + 1]; ++x) {
                        const float ux = unitX(static_cast<float>(x)), uy = unitY(static_cast<float>(y));
                        const float value = (1 + (paint::fbm(seed_ + 3, ux / 7, uy / 7) - 0.5f) * 0.26f +
                                             (paint::fbm(seed_ + 4, ux / 1.3f, uy / 1.3f) - 0.5f) * 0.2f) *
                                            (m.shade ? m.shade(ux, uy) : 1.0f);
                        put(x, y, painted(c, value, m.main, parchment), 1);
                    }
            }
            continue;
        }
        // One line is laid down once, however much it crosses itself.
        const std::size_t wide = static_cast<std::size_t>(toX - fromX) + 1;
        cover.assign(wide * (static_cast<std::size_t>(toY - fromY) + 1), 0.0f);
        float whole = 0, gone = 0;
        for (std::size_t i = 0; i + 1 < m.at.size(); ++i)
            whole += std::hypot(m.at[i + 1].x - m.at[i].x, m.at[i + 1].y - m.at[i].y);
        for (std::size_t i = 0; i + 1 < m.at.size(); ++i) {
            const float ax = m.at[i].x * k - ox, ay = m.at[i].y * k - oy, dx = (m.at[i + 1].x - m.at[i].x) * k,
                        dy = (m.at[i + 1].y - m.at[i].y) * k;
            const float len = std::hypot(dx, dy) / k, along = whole > 0 ? gone / whole : 0;
            gone += len;
            const float hand = 0.62f + 0.76f * paint::noise(seed_ + 5, m.at[i].x / 4, m.at[i].y / 4);
            const float r = std::max(0.5f, m.width * hand * (1 - m.taper * along) * k * 0.5f);
            const int px0 = std::max(fromX, static_cast<int>(std::min(ax, ax + dx) - r - 1)),
                      px1 = std::min(toX, static_cast<int>(std::max(ax, ax + dx) + r + 1)),
                      py0 = std::max(fromY, static_cast<int>(std::min(ay, ay + dy) - r - 1)),
                      py1 = std::min(toY, static_cast<int>(std::max(ay, ay + dy) + r + 1));
            for (int y = py0; y <= py1; ++y)
                for (int x = px0; x <= px1; ++x) {
                    const float px = static_cast<float>(x) + 0.5f - ax, py = static_cast<float>(y) + 0.5f - ay,
                                t = std::clamp((px * dx + py * dy) / std::max(1e-6f, dx * dx + dy * dy), 0.0f, 1.0f);
                    float& c = cover[static_cast<std::size_t>(y - fromY) * wide + static_cast<std::size_t>(x - fromX)];
                    c = std::max(c, std::clamp(r - std::hypot(px - dx * t, py - dy * t) + 0.5f, 0.0f, 1.0f));
                }
        }
        for (int y = fromY; y <= toY; ++y)
            for (int x = fromX; x <= toX; ++x)
                if (const float c =
                        cover[static_cast<std::size_t>(y - fromY) * wide + static_cast<std::size_t>(x - fromX)];
                    c > 0)
                    put(x, y, ink, c * m.strong * 0.95f);
    }

    Model::Picture out;
    out.w = part.w, out.h = part.h;
    out.rgba.assign(static_cast<std::size_t>(out.w) * static_cast<std::size_t>(out.h) * 4, 0);
    for (int y = 0; y < out.h; ++y)
        for (int x = 0; x < out.w; ++x) {
            float s[4] = {};
            for (int j = 0; j < kFine; ++j)
                for (int i = 0; i < kFine; ++i)
                    for (std::size_t c = 0; c < 4; ++c)
                        s[c] += rgba[(static_cast<std::size_t>(y * kFine + j) * static_cast<std::size_t>(w) +
                                      static_cast<std::size_t>(x * kFine + i)) *
                                         4 +
                                     c];
            if (s[3] <= 0) continue;
            std::uint8_t* p = &out.rgba[(static_cast<std::size_t>(y) * static_cast<std::size_t>(out.w) +
                                         static_cast<std::size_t>(x)) *
                                        4];
            for (std::size_t c = 0; c < 3; ++c)
                p[c] = static_cast<std::uint8_t>(std::clamp(s[c] / s[3] * 255 + 0.5f, 0.0f, 255.0f));
            p[3] = static_cast<std::uint8_t>(std::clamp(s[3] / (kFine * kFine) * 255 + 0.5f, 0.0f, 255.0f));
        }
    return out;
}

} // namespace dnd::stamps
