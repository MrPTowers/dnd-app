// Moving water among the stamps (#261): the whirlpool, drawn flat.

#include "core/stamp_flat.h"
#include "core/stamp_sea.h"
#include "core/world_paint_piece.h"

#include <algorithm>
#include <cmath>

namespace dnd::stamps {

Model::Picture whirlpool(float scale, bool parchment, std::uint32_t color, int) {
    const Tone sea = toneOf(color), ink = toneOf(parchment ? 0x5a3620 : 0x12263a),
               foam = toneOf(parchment ? 0xf1e2bb : 0xeaf4f1);
    return flat(108, 72, scale, [=](float ux, float uy, Tone& c) {
        const float wx = (paint::fbm(701, ux / 7, uy / 7) - 0.5f) * 3, x = ux - 54 + wx,
                    sink = 1 - ease(0, 34, std::hypot(ux - 54, (uy - 32) / 0.62f));
        const float y = (uy - 32 - 5 * sink) / 0.62f + wx; // its middle lies deeper
        const float r = std::hypot(x, y) + 0.01f, a = std::atan2(y, x), q = a - 2.5f * std::log(r / 48 + 0.03f);
        const float px = std::cos(q), py = std::sin(q);
        const float drift = (paint::fbm(702, px * 2.2f + r / 26, py * 2.2f) - 0.5f) * 2.6f;
        const float arms = std::sin(q * 4 + drift), fine = std::sin(q * 13 + drift * 3 + r * 0.05f),
                    thin = std::sin(q * 27 - drift * 4);
        const float depth = 1 - ease(3, 40, r), hole = 1 - ease(3.5f, 9, r);
        // The far wall of the funnel is dark, the near one catches the light.
        const float slope = std::sin(a - 0.5f) * depth * (1 - hole);
        const float value = 1.04f - 0.46f * depth + 0.30f * slope + 0.10f * arms + 0.05f * fine +
                            0.10f * (paint::fbm(703, ux / 1.4f, uy / 1.4f) - 0.5f);
        c = parchment ? mix(mix(toneOf(0x8d6c49), toneOf(0xe6d2a4), std::clamp(value, 0.0f, 1.0f)),
                            lit(sea, 0.5f + value * 0.7f), 0.24f)
                      : lit(sea, value);
        c = mix(c, ink, 0.86f * hole);
        const float broken = ease(0.34f, 0.62f, paint::fbm(704, px * 3 + r / 9, py * 3));
        const float crest = ease(0.80f, 0.93f, arms) * (0.35f + 0.65f * broken),
                    strand = ease(0.86f, 0.97f, fine) * broken * 0.75f,
                    hair = ease(0.9f, 1, thin) * (1 - broken) * 0.4f;
        const float white = std::max({crest, strand, hair}) * (1 - hole) * ease(5, 12, r);
        // Ink along the inner side of each arm.
        const float pen = std::max(ease(0.52f, 0.62f, arms) * (1 - ease(0.70f, 0.80f, arms)) * 0.75f,
                                   ease(0.95f, 1, -fine) * 0.4f * broken) *
                          ease(4, 10, r) * (0.4f + 0.6f * paint::noise(705, ux / 3, uy / 3));
        c = mix(mix(c, ink, pen), foam, white * (parchment ? 0.8f : 0.92f));
        const float edge = 1 - ease(33, 49, r + 5 * (paint::fbm(706, px * 3, py * 3) - 0.5f) - 4 * arms);
        const float solid = edge * (parchment ? 0.85f : 0.95f);
        return std::max(solid, std::max(white * 0.9f, parchment ? pen * 0.8f : 0.0f) * (1 - ease(40, 52, r)));
    });
}

} // namespace dnd::stamps
