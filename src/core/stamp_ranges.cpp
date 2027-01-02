// Mountains and crags as pen drawings (#552): a ridge running down from the peak, ribs to both sides of it, the left
// ones in the light.

#include "core/stamp_ranges.h"

#include "core/stamp_drawn.h"
#include "core/world_paint_piece.h"

#include <algorithm>
#include <cmath>

namespace dnd::stamps {

namespace {

struct Rib {
    Path line;
    float from; // where on the ridge it starts
};

// The ribs of one side, from its outline to the ridge. `way`: -1 the left side, 1 the right.
std::vector<Rib> ribsOf(const Drawn& d, const Mount& m, const Path& ridge, float way, int salt) {
    std::vector<Rib> out;
    const Spot low = ridge.back();
    const float edge = m.x + way * (way < 0 ? m.left : m.right);
    for (int i = 0; i <= m.ribs; ++i) {
        const float u = static_cast<float>(i) / static_cast<float>(m.ribs);
        const float from = i == 0 ? 0 : 0.9f * std::pow(u, 0.95f) + 0.07f * (d.chance(salt + i) - 0.5f);
        const Spot a = spotAlong(ridge, from);
        const Spot b{edge + (low.x - edge) * std::pow(u, 0.9f), m.foot - m.high * 0.05f +
                                                                    std::sin(u * kPi / 2) * m.high * 0.07f +
                                                                    m.high * 0.07f * (d.chance(salt + 20 + i) - 0.5f)};
        constexpr int kSteps = 11;
        Path rib;
        for (int s = 0; s <= kSteps; ++s) {
            const float t = static_cast<float>(s) / kSteps, free = std::min(1.0f, 4 * t * (1 - t));
            const float steep = 1 - std::pow(1 - t, m.flare); // it gets flatter toward its foot
            const float rough = (i == 0 ? 0.085f : 0.055f) * m.jag * m.high * free;
            const float step = (d.chance(salt + 50 + i * 20 + s) - 0.5f) * rough;
            const float broad =
                (paint::noise(static_cast<std::uint32_t>(salt + i), t * 3.2f, 0.5f) - 0.5f) * rough * 1.5f;
            rib.push_back({a.x + (b.x - a.x) * t + step * 0.5f, a.y + (b.y - a.y) * steep + step + broad});
        }
        out.push_back({std::move(rib), from});
    }
    return out;
}

void side(Drawn& d, const Mount& m, const PenColors& c, const Path& ridge, const std::vector<Rib>& ribs, bool sunny,
          int salt) {
    for (std::size_t i = 0; i + 1 < ribs.size(); ++i) {
        const Path &upper = ribs[i].line, &lower = ribs[i + 1].line;
        Path band = upper;
        band.insert(band.end(), lower.rbegin(), lower.rend());
        for (int s = 7; s > 0; --s) // back up the ridge
            band.push_back(
                spotAlong(ridge, ribs[i].from + (ribs[i + 1].from - ribs[i].from) * static_cast<float>(s) / 8));
        const float own = d.chance(salt + 300 + static_cast<int>(i));
        d.fill(band, [&, own](float x, float y) {
            const Near up = nearest(upper, x, y), down = nearest(lower, x, y);
            const float across = up.far / std::max(0.01f, up.far + down.far), t = std::min(up.along, down.along);
            const float grain = d.speck(x, y, 1),
                        cloud = paint::fbm(static_cast<std::uint32_t>(salt) + 7, x / 9, y / 9);
            Ink out;
            if (sunny) { // light lies on a rib's upper side and runs out in specks
                const float light = 1.3f - across * 1.05f - 0.45f * t + 0.25f * (own - 0.5f) + 0.5f * (cloud - 0.5f);
                out.tone = mix(c.main, c.pale, ease(0.05f, 0.9f, light) * 0.9f);
                if (grain < 0.6f * ease(-0.2f, 0.7f, light)) out.tone = mix(out.tone, c.pale, 0.75f);
                out.tone = mix(out.tone, c.dark, 0.4f * ease(0.8f, 1, across));
            } else {
                const float deep = 0.95f - across * 0.9f + 0.3f * (own - 0.5f) + 0.5f * (cloud - 0.5f) - 0.2f * t;
                out.tone = mix(lit(c.main, 0.97f), c.dark, ease(0.0f, 0.9f, deep));
                if (grain < 0.4f * ease(0.1f, 0.9f, 1 - deep)) out.tone = mix(out.tone, c.main, 0.55f);
                if (grain > 1 - 0.25f * deep) out.tone = mix(out.tone, c.line, 0.35f);
            }
            out.solid = 1 - ease(m.fade, 0.99f, std::max(up.along, down.along));
            return out;
        });
    }
    // A few short strokes between the ribs, the way these run.
    for (std::size_t i = 0; i + 1 < ribs.size(); ++i)
        for (int n = 0; n < (sunny ? 2 : 3); ++n) {
            const int k = salt + 500 + static_cast<int>(i) * 10 + n;
            const float w = 0.3f + 0.5f * d.chance(k), from = 0.15f + 0.5f * d.chance(k + 100),
                        to = from + 0.1f + 0.16f * d.chance(k + 200);
            Path stroke;
            for (int s = 0; s <= 4; ++s) {
                const float t = from + (to - from) * static_cast<float>(s) / 4;
                const Spot a = spotAlong(ribs[i].line, t), b = spotAlong(ribs[i + 1].line, t);
                stroke.push_back({a.x + (b.x - a.x) * w, a.y + (b.y - a.y) * w});
            }
            d.line(stroke, m.high * 0.008f * m.pen, c.line, 0.6f, 0.1f, sunny ? 0.55f : 0.75f);
        }
    for (std::size_t i = 1; i + 1 < ribs.size(); ++i) {
        // Some stop early and go on a little farther down.
        const float stop = 0.72f + 0.28f * d.chance(salt + 400 + static_cast<int>(i));
        Path rib;
        for (int s = 0; s <= 14; ++s) rib.push_back(spotAlong(ribs[i].line, stop * static_cast<float>(s) / 14));
        d.line(rib, m.high * 0.0125f * m.pen, c.line, 0.9f, 0.1f, 0.95f);
    }
    d.line(ribs.front().line, m.high * 0.017f * m.pen, c.line, 0.9f, 0.08f);
}

} // namespace

void mount(Drawn& d, const Mount& m, const PenColors& c, int salt) {
    Path ridge;
    constexpr int kSteps = 9;
    for (int i = 0; i <= kSteps; ++i) {
        const float t = static_cast<float>(i) / kSteps;
        const float zig = (i & 1 ? 1.0f : -1.0f) * (0.35f + 0.65f * d.chance(salt + 900 + i));
        ridge.push_back({m.x + m.lean * m.high * t + (i == 0 ? 0 : zig * m.jag * m.high * 0.034f),
                         m.foot - m.high * (1 - t) + m.high * 0.03f * t});
    }
    const auto left = ribsOf(d, m, ridge, -1, salt), right = ribsOf(d, m, ridge, 1, salt + 1000);
    side(d, m, c, ridge, left, true, salt);
    side(d, m, c, ridge, right, false, salt + 1000);
    Path top;
    for (int s = 0; s <= 16; ++s) top.push_back(spotAlong(ridge, 0.9f * static_cast<float>(s) / 16));
    d.line(top, m.high * 0.015f * m.pen, c.line, 1, 0.12f);
}

} // namespace dnd::stamps
