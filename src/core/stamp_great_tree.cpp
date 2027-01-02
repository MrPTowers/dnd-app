// A very old tree as a colored pen drawing (#548): a wide ragged crown on a trunk of twisted strands.

#include "core/stamp_drawn.h"
#include "core/stamp_ranges.h"
#include "core/world_paint_piece.h"

#include <algorithm>
#include <cmath>

namespace dnd::stamps {

namespace {

// One strand of the trunk, from a limb's tip to a root: lit on its left, in the shade on its right.
void strand(Drawn& d, const Path& way, float tip, float foot, const PenColors& p, int salt) {
    const Path mid = shaky(way, 6, d, salt, 0.35f);
    const auto wide = [&](float t) { return tip + (foot - tip) * std::pow(t, 0.75f); };
    Path left, right;
    const auto n = static_cast<int>(mid.size());
    for (int i = 0; i < n; ++i) {
        const Spot a = mid[static_cast<std::size_t>(std::max(0, i - 1))],
                   b = mid[static_cast<std::size_t>(std::min(n - 1, i + 1))], c = mid[static_cast<std::size_t>(i)];
        const float long_ = std::max(0.01f, std::hypot(b.x - a.x, b.y - a.y)),
                    w = wide(static_cast<float>(i) / static_cast<float>(n - 1)) / 2;
        const float nx = (b.y - a.y) / long_, ny = -(b.x - a.x) / long_;
        left.push_back({c.x - nx * w, c.y - ny * w}), right.push_back({c.x + nx * w, c.y + ny * w});
    }
    Path around = left;
    around.insert(around.end(), right.rbegin(), right.rend());
    d.fill(around, [&](float x, float y) {
        const Near a = nearest(left, x, y), b = nearest(right, x, y);
        const float side = a.far / std::max(0.01f, a.far + b.far);
        const float grain = paint::noise(static_cast<std::uint32_t>(salt), side * 7, a.along * 9),
                    cloud = paint::fbm(static_cast<std::uint32_t>(salt) + 1, x / 7, y / 7);
        const float light = 0.95f - 1.0f * side + 0.45f * (grain - 0.5f) + 0.5f * (cloud - 0.5f) - 0.25f * a.along;
        const Tone t = light < 0.45f ? mix(p.dark, p.main, ease(-0.15f, 0.45f, light))
                                     : mix(p.main, p.pale, 0.75f * ease(0.45f, 1, light));
        return Ink{t, ease(0, 0.07f, a.along)};
    });
    d.line(left, 1.0f, p.line, 0.2f, 0.7f, 0.9f);
    d.line(right, 1.5f, p.line, 0.2f, 0.9f);
}

} // namespace

Model::Picture ancientTree(float scale, bool parchment, std::uint32_t color, int variant) {
    Drawn d(172, 142, scale, 10500 + static_cast<std::uint32_t>(variant) * 59);
    const PenColors p = penColors(color, 0xd2cf88);
    const Tone main = toneOf(color), rim = mix(lit(main, 0.34f), toneOf(0x241e0c), 0.45f), rust = toneOf(0x7a5524);
    PenColors bark = penColors(0x6f5140, 0xb08f7a);
    bark.dark = toneOf(0x3f2a1e), bark.line = toneOf(0x2a1c10);
    const float way = variant ? -1.0f : 1.0f;
    const auto seed = static_cast<std::uint32_t>(400 + variant * 10);
    const auto at = [&](float x, float y) { return Spot{86 + way * (x - 86), y}; };
    // The crown's outline, as how far it reaches in a direction: broad boughs, then ragged leaves.
    const Spot c = at(86, 52);
    const auto reach = [&](float x, float y) {
        const float dx = (x - c.x) / 77, dy = (y - c.y) / (y < c.y ? 45.0f : 40.0f), a = std::atan2(dy, dx);
        const float bough = paint::noise(seed + 1, 7 + 2.6f * std::cos(a), 7 + 2.6f * std::sin(a)) - 0.5f;
        const float leaf = paint::noise(seed + 2, x / 3.4f, y / 3.4f) - 0.5f,
                    fine = paint::noise(seed + 3, x / 1.5f, y / 1.5f) - 0.5f;
        return std::hypot(dx, dy) * (1 + 0.30f * bough) + 0.045f * leaf + 0.02f * fine;
    };
    const Path all{{0, 0}, {172, 0}, {172, 142}, {0, 142}};
    const auto crown = [&](bool front) {
        d.fill(all, [&](float x, float y) {
            const float r = reach(x, y);
            if (r > 1.02f) return Ink{rim, 0};
            const float u = way * (x - c.x) / 77, v = (y - c.y) / 45;
            const float cloud = paint::fbm(seed + 4, x / 15, y / 11) - 0.5f,
                        tuft = paint::fbm(seed + 5, x / 4.5f, y / 3.6f) - 0.5f,
                        leaf = paint::noise(seed + 6, x / 1.3f, y / 1.1f) - 0.5f;
            const float light = 0.52f - 0.34f * v - 0.10f * u + 1.15f * cloud + 0.8f * tuft + 0.35f * leaf;
            Tone t = light < 0.5f ? mix(p.dark, p.main, ease(0.0f, 0.5f, light))
                                  : mix(p.main, p.pale, 0.72f * ease(0.5f, 1.15f, light));
            // Rusty leaves low in the middle, above the trunk.
            const float low = ease(0.05f, 0.5f, v) * (1 - ease(0.35f, 0.8f, std::abs(u)));
            t = mix(t, rust, 0.55f * low * ease(-0.15f, 0.2f, tuft + cloud));
            // The dark rim, which the leaves bite into.
            const float edge = 1 - r - 0.055f - 0.045f * ease(-0.2f, 0.9f, v) + 0.16f * tuft + 0.05f * leaf;
            t = mix(rim, t, ease(-0.012f, 0.012f, edge));
            const float solid = 1 - ease(0.99f, 1.01f, r);
            // In front of the trunk there are only tufts.
            if (front) return Ink{t, solid * ease(0.06f, 0.1f, tuft + 0.5f * cloud - 0.35f * std::abs(u) + 0.02f)};
            return Ink{t, solid};
        });
    };
    // Its shade on the ground.
    d.fill(all, [&](float x, float y) {
        const float r = std::hypot((x - c.x) / 52, (y - 128) / 11);
        return Ink{rim, 0.5f * (1 - ease(0.3f, 1, r + 0.3f * (paint::fbm(seed + 8, x / 9, y / 5) - 0.5f)))};
    });
    crown(false);
    strand(d, {at(126, 72), at(113, 78), at(104, 88), at(99, 101), at(106, 118), at(124, 130)}, 2.4f, 10, bark, 1000);
    strand(d, {at(44, 76), at(58, 79), at(70, 89), at(80, 102), at(78, 118), at(56, 129)}, 2.4f, 10, bark, 1100);
    strand(d, {at(118, 50), at(110, 64), at(96, 78), at(91, 94), at(98, 114), at(113, 136)}, 2.2f, 12, bark, 1200);
    strand(d, {at(58, 60), at(67, 73), at(81, 86), at(91, 101), at(90, 120), at(72, 136)}, 2.4f, 15, bark, 1300);
    strand(d, {at(91, 58), at(88, 74), at(90, 90), at(99, 105), at(101, 121), at(95, 138)}, 2.6f, 12, bark, 1400);
    // Twigs that show between the leaves.
    for (const Path& twig : {Path{at(115, 52), at(119, 44), at(125, 38)}, Path{at(110, 60), at(118, 56), at(124, 55)},
                             Path{at(60, 61), at(53, 55), at(48, 54)}, Path{at(74, 58), at(68, 53), at(61, 54)},
                             Path{at(30, 47), at(37, 52), at(41, 53), at(47, 48)}, Path{at(40, 52), at(41, 57)},
                             Path{at(94, 62), at(98, 55), at(97, 49)}, Path{at(47, 73), at(41, 69), at(36, 70)}})
        d.line(shaky(twig, 4, d, static_cast<int>(twig[0].x * 7), 0.4f), 1.5f, bark.line, 0.7f, 0.15f, 0.9f);
    crown(true);
    d.fade([&](float x, float y) {
        return y < 100 ? 1 : 1 - ease(128, 139, y + 5 * (paint::noise(seed + 9, x / 4, y / 4) - 0.5f));
    });
    return d.finish(parchment, color);
}

} // namespace dnd::stamps
