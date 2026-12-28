#pragma once

// Stamps painted spot by spot instead of from a solid model: water and weather (#261).

#include "core/stamp_model.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace dnd::stamps {

inline constexpr float kPi = 3.14159265f;
inline constexpr int kFine = 2;

struct Tone {
    float r, g, b;
};
inline Tone toneOf(std::uint32_t c) {
    return {static_cast<float>(c >> 16 & 255) / 255, static_cast<float>(c >> 8 & 255) / 255,
            static_cast<float>(c & 255) / 255};
}
inline Tone mix(Tone a, Tone b, float t) {
    return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t};
}
inline Tone lit(Tone a, float f) { return {std::min(1.0f, a.r * f), std::min(1.0f, a.g * f), std::min(1.0f, a.b * f)}; }
inline float ease(float a, float b, float x) {
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

// Paints each spot of a picture w by h units; `at` gives its color and how solid it is.
template <typename F>
Model::Picture flat(float w, float h, float scale, F at) {
    Model::Picture out;
    out.w = std::max(1, static_cast<int>(w * scale)), out.h = std::max(1, static_cast<int>(h * scale));
    out.rgba.reserve(static_cast<std::size_t>(out.w) * static_cast<std::size_t>(out.h) * 4);
    for (int y = 0; y < out.h; ++y)
        for (int x = 0; x < out.w; ++x) {
            Tone sum{0, 0, 0};
            float solid = 0;
            for (int s = 0; s < kFine * kFine; ++s) {
                Tone c{0, 0, 0};
                const float a =
                    std::clamp(at((static_cast<float>(x) + (static_cast<float>(s % kFine) + 0.5f) / kFine) / scale,
                                  (static_cast<float>(y) + (static_cast<float>(s >> 1) + 0.5f) / kFine) / scale, c),
                               0.0f, 1.0f);
                sum = {sum.r + c.r * a, sum.g + c.g * a, sum.b + c.b * a};
                solid += a;
            }
            const float f = solid > 0 ? 1 / solid : 0;
            for (const float c : {sum.r * f, sum.g * f, sum.b * f, solid / (kFine * kFine)})
                out.rgba.push_back(static_cast<std::uint8_t>(std::lround(std::clamp(c, 0.0f, 1.0f) * 255)));
        }
    return out;
}

} // namespace dnd::stamps
