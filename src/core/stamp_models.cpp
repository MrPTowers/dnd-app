// The stamps themselves, as models (#261). Sizes in units; a stamp is about 100 wide.

#include "core/stamp_model.h"

#include "core/stamp_parts.h"
#include "core/world_paint_piece.h"

#include <algorithm>
#include <cmath>

namespace dnd::stamps {

namespace {

constexpr float kPi = 3.14159265f;

} // namespace

// A great mountain: ridges running down from its peak, the ground between them falling away on both sides.
void mountainModel(Model& m, std::uint32_t rock) {
    struct Ridge {
        V a, b;
    };
    std::vector<Ridge> all;
    std::vector<Line> spines;
    int n = 0;
    const auto run = [&](V from, float angle, float reach, int bends, bool forks) {
        Line l{from};
        V at = from;
        for (int i = 0; i < bends; ++i) {
            const float t = static_cast<float>(i + 1) / static_cast<float>(bends);
            const float a = angle + (m.chance(++n) - 0.5f) * 1.1f;
            const float step = reach / static_cast<float>(bends);
            const V to{at.x + std::cos(a) * step, at.y + std::sin(a) * step,
                       from.z * std::pow(1 - t, 1.12f) * (0.93f + 0.14f * m.chance(++n))};
            all.push_back({at, to});
            l.push_back(to);
            if (forks && i > 0 && i + 1 < bends) {
                const float side = i % 2 ? 1.0f : -1.0f;
                V f = to;
                Line k{f};
                for (int j = 0; j < 2; ++j) {
                    const float b = a + side * (0.95f + 0.3f * m.chance(++n));
                    const V g{f.x + std::cos(b) * reach * 0.22f, f.y + std::sin(b) * reach * 0.22f,
                              to.z * (j ? 0.0f : 0.45f)};
                    all.push_back({f, g});
                    k.push_back(g);
                    f = g;
                }
                spines.push_back(k);
            }
            at = to;
        }
        spines.push_back(l);
    };
    const V peak{-4, -6, 66};
    for (int i = 0; i < 7; ++i)
        run(peak, 0.35f + static_cast<float>(i) * kPi / 3.5f + (m.chance(i + 200) - 0.5f) * 0.4f, 46, 6, true);
    const V low{20, -22, 40}, small{-26, 14, 33};
    for (int i = 0; i < 5; ++i) run(low, 0.2f + static_cast<float>(i) * 1.257f, 27, 4, i % 2 == 0);
    for (int i = 0; i < 5; ++i) run(small, 0.7f + static_cast<float>(i) * 1.257f, 25, 4, i % 2 == 0);
    const auto height = [&](float x, float y) {
        const float wx = x + (paint::fbm(71, x / 9, y / 9) - 0.5f) * 5,
                    wy = y + (paint::fbm(72, x / 9, y / 9) - 0.5f) * 5;
        float h = -1;
        for (const Ridge& r : all) {
            const float dx = r.b.x - r.a.x, dy = r.b.y - r.a.y;
            const float t =
                std::clamp(((wx - r.a.x) * dx + (wy - r.a.y) * dy) / std::max(0.01f, dx * dx + dy * dy), 0.0f, 1.0f);
            const float d = std::hypot(wx - r.a.x - dx * t, wy - r.a.y - dy * t), z = r.a.z + (r.b.z - r.a.z) * t;
            h = std::max(h, z - d * (1.9f + z * 0.014f));
        }
        return h;
    };
    const Paint stone = mainOf(Stuff::Rock, rock), snow{Stuff::Plain, 0xe9edf0};
    constexpr float kStep = 1.0f;
    constexpr int kSpan = 54;
    const auto at = [&](int i, int j) {
        const float x = static_cast<float>(i) * kStep, y = static_cast<float>(j) * kStep;
        return V{x, y, height(x, y)};
    };
    std::vector<V> grid;
    for (int i = -kSpan; i <= kSpan; ++i)
        for (int j = -kSpan; j <= kSpan; ++j) grid.push_back(at(i, j));
    m.part();
    const std::size_t w = 2 * kSpan + 1;
    for (std::size_t i = 0; i + 1 < w; ++i)
        for (std::size_t j = 0; j + 1 < w; ++j) {
            const V a = grid[i * w + j], b = grid[(i + 1) * w + j], c = grid[(i + 1) * w + j + 1],
                    d = grid[i * w + j + 1];
            if (std::max({a.z, b.z, c.z, d.z}) < 0) continue;
            const float line = 47 + (paint::fbm(73, a.x / 5, a.y / 5) - 0.5f) * 26;
            const Paint& p = (a.z + c.z) / 2 > line ? snow : stone;
            m.face({a, b, c}, p);
            m.face({a, c, d}, p);
        }
    for (Line& l : spines) { // the ridges themselves, inked where they show
        for (V& v : l) v.z = height(v.x, v.y) + 0.4f;
        m.ink(bend(l, 4), 0.75f, 0.85f);
    }
}

} // namespace dnd::stamps
