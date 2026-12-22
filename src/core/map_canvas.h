#pragma once

// A picture drawn pixel by pixel (#507): the generated map's renderer and its furniture (#517) draw on it.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace dnd {

struct Canvas {
    int w, h;
    std::vector<std::uint8_t> px;
    Canvas(int width, int height) : w(width), h(height), px(static_cast<std::size_t>(width) * height * 4, 255) {}
    void blend(int x, int y, std::uint32_t rgb, double a) {
        if (x < 0 || y < 0 || x >= w || y >= h || a <= 0) return;
        std::uint8_t* p = &px[(static_cast<std::size_t>(y) * w + x) * 4];
        const double k = std::min(1.0, a);
        const auto mix = [k](std::uint8_t from, std::uint32_t to) {
            const double v = from + (static_cast<double>(to & 255) - from) * k;
            return static_cast<std::uint8_t>(std::clamp(v + 0.5, 0.0, 255.0));
        };
        p[0] = mix(p[0], rgb >> 16);
        p[1] = mix(p[1], rgb >> 8);
        p[2] = mix(p[2], rgb);
        p[3] = 255;
    }
    void set(int x, int y, std::uint32_t rgb) { blend(x, y, rgb, 1); }
    void rect(double x0, double y0, double x1, double y1, std::uint32_t rgb, double a = 1) {
        const int ix0 = std::max(0, static_cast<int>(std::floor(x0))),
                  iy0 = std::max(0, static_cast<int>(std::floor(y0)));
        const int ix1 = std::min(w, static_cast<int>(std::ceil(x1))),
                  iy1 = std::min(h, static_cast<int>(std::ceil(y1)));
        for (int y = iy0; y < iy1; ++y)
            for (int x = ix0; x < ix1; ++x) blend(x, y, rgb, a);
    }
    void frame(double x0, double y0, double x1, double y1, double t, std::uint32_t rgb) {
        rect(x0, y0, x1, y0 + t, rgb);
        rect(x0, y1 - t, x1, y1, rgb);
        rect(x0, y0, x0 + t, y1, rgb);
        rect(x1 - t, y0, x1, y1, rgb);
    }
    // A filled circle, or (width > 0) its outline that wide; soft edges.
    void disc(double cx, double cy, double r, std::uint32_t rgb, double a = 1, double width = 0) {
        for (int y = static_cast<int>(cy - r) - 1; y <= static_cast<int>(cy + r) + 1; ++y)
            for (int x = static_cast<int>(cx - r) - 1; x <= static_cast<int>(cx + r) + 1; ++x) {
                const double d = std::hypot(x + 0.5 - cx, y + 0.5 - cy);
                double cover = std::clamp(r + 0.5 - d, 0.0, 1.0);
                if (width > 0) cover = std::min(cover, std::clamp(d - (r - width) + 0.5, 0.0, 1.0));
                if (cover > 0) blend(x, y, rgb, a * cover);
            }
    }
};

inline std::uint32_t shade(std::uint32_t rgb, double k) { // k < 1 darker, > 1 lighter
    const auto c = [&](int shift) {
        return static_cast<std::uint32_t>(std::clamp(((rgb >> shift) & 255) * k, 0.0, 255.0)) << shift;
    };
    return c(16) | c(8) | c(0);
}

} // namespace dnd
