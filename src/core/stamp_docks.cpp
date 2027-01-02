// Docks seen from above, of weathered planks, as colored pen drawings (#548).

#include "core/stamp_drawn.h"
#include "core/stamp_ranges.h"
#include "core/world_paint_piece.h"

#include <algorithm>
#include <cmath>

namespace dnd::stamps {

namespace {

// A walk from `a` to `b`; its planks lie across it and stick out unevenly.
void walk(Drawn& d, Spot a, Spot b, float wide, const PenColors& p, int salt) {
    const float long_ = std::hypot(b.x - a.x, b.y - a.y), ux = (b.x - a.x) / long_, uy = (b.y - a.y) / long_;
    const auto at = [&](float along, float off) {
        return Spot{a.x + ux * along - uy * off, a.y + uy * along + ux * off};
    };
    const int planks = std::max(3, static_cast<int>(long_ / 3.6f));
    const float each = long_ / static_cast<float>(planks);
    for (const float off : {-0.36f, 0.36f}) // posts below it
        for (float t = 3; t < long_; t += 13) {
            const Spot q = at(t, off * wide);
            d.line({q, {q.x + 1, q.y + 7}}, 2.6f, p.line, 1, 0.8f);
        }
    for (int i = 0; i < planks; ++i) {
        const int k = salt + i * 7;
        const float from = each * static_cast<float>(i), to = from + each * 1.02f;
        const float l = -wide / 2 - 1.6f * d.chance(k), r = wide / 2 + 1.6f * d.chance(k + 1),
                    skew = sway(d, k + 2, 0.5f), own = d.chance(k + 3);
        const Path plank{at(from + skew, l), at(to + skew, l), at(to - skew, r), at(from - skew, r)};
        d.fill(plank, [&](float x, float y) {
            const float grain =
                paint::noise(static_cast<std::uint32_t>(k), (x * ux + y * uy) / 0.7f, (y * ux - x * uy) / 7);
            const float light = 0.5f + 0.7f * (own - 0.5f) + 0.5f * (grain - 0.5f);
            return Ink{light < 0.5f ? mix(p.dark, p.main, ease(0, 0.5f, light))
                                    : mix(p.main, p.pale, 0.6f * ease(0.5f, 1, light)),
                       1};
        });
        d.line({at(to + skew, l), at(to - skew, r)}, 0.8f, p.line, 1, 1, 0.8f);
        d.line({at(from + skew, l), at(to + skew, l)}, 1.3f, p.line, 1, 1);
        d.line({at(from - skew, r), at(to - skew, r)}, 1.5f, p.line, 1, 1);
    }
    d.line({at(0, -wide / 2), at(0, wide / 2)}, 1.3f, p.line, 1, 1);
    d.line({at(long_, -wide / 2 - 1), at(long_, wide / 2 + 1)}, 1.5f, p.line, 1, 1);
}

} // namespace

Model::Picture docks(float scale, bool parchment, std::uint32_t color, int variant) {
    Drawn d(110, 84, scale, 12100 + static_cast<std::uint32_t>(variant) * 23);
    PenColors p = penColors(color, 0xc4ada0);
    p.line = mix(lit(p.main, 0.34f), toneOf(0x1a1210), 0.45f);
    switch (variant) {
    case 0: walk(d, {12, 42}, {98, 42}, 15, p, 1); break; // the shore is on the left
    case 1:                                               // with one arm
        walk(d, {60, 44}, {72, 12}, 13, p, 1000);
        walk(d, {10, 48}, {98, 42}, 16, p, 1);
        break;
    case 2: // ending in a cross
        walk(d, {84, 10}, {78, 76}, 15, p, 1000);
        walk(d, {8, 44}, {84, 42}, 16, p, 1);
        break;
    default: // arms to both sides
        walk(d, {44, 42}, {56, 10}, 13, p, 1000);
        walk(d, {76, 42}, {88, 14}, 12, p, 2000);
        walk(d, {8, 46}, {102, 40}, 15, p, 1);
        walk(d, {62, 46}, {54, 76}, 13, p, 3000);
    }
    return d.finish(parchment, color);
}

} // namespace dnd::stamps
