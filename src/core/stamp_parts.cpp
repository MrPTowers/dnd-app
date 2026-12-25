#include "core/stamp_parts.h"

#include "core/world_paint_piece.h"

#include <algorithm>
#include <cmath>

namespace dnd::stamps {

namespace {
constexpr float kPi = 3.14159265f;
} // namespace

void opening(Model& m, int side, float wall, float x, float z, float w, float h, bool round, Paint p) {
    m.part();
    Line l;
    const auto put = [&](float a, float b) { l.push_back(side == 0 ? V{a, wall + 0.12f, b} : V{wall + 0.12f, a, b}); };
    if (round)
        for (int i = 0; i <= 6; ++i) {
            const float a = kPi * static_cast<float>(i) / 6;
            put(x - w / 2 * std::cos(a), z + h - w / 2 + w / 2 * std::sin(a));
        }
    else
        put(x - w / 2, z + h), put(x + w / 2, z + h);
    put(x + w / 2, z), put(x - w / 2, z);
    m.face(l, p);
}

void house(Model& m, const House& h, int n) {
    m.at({h.x, h.y, 0}, h.turn);
    const V c{-h.len / 2, -h.deep / 2, 0};
    m.gable(c, {h.len, h.deep, h.tall}, h.roof, 0.9f, h.wall, h.top);
    const bool turned = std::fabs(h.turn) > 0.7f;
    const Paint glow{Stuff::Dark, 0x3a2a1c};
    const float k = std::min(1.0f, h.tall / 6.5f); // small houses have small doors
    // The two walls that show: a long side and a gable end. Turned a quarter, they're the other ones.
    const float front = h.deep / 2, end = turned ? -h.len / 2 - 0.24f : h.len / 2;
    opening(m, 0, front, h.len * 0.16f, 0, 1.7f * k, 3.2f * k, true);
    for (const float t : {-0.3f, 0.36f})
        if (h.len > 9) opening(m, 0, front, h.len * t, h.tall * 0.45f, 1.1f * k, 1.5f * k, false, glow);
    if (turned) // seen from the other side
        for (const float t : {-0.28f, 0.0f, 0.28f})
            opening(m, 0, -front - 0.24f, h.len * t, h.tall * 0.4f, 1.1f * k, 1.6f * k, false, glow);
    opening(m, 1, end, 0, h.tall * 0.85f, 1.2f * k, 1.8f * k, false, glow);
    opening(m, 1, end, -h.deep * 0.12f, 0, 1.8f * k, 3.3f * k, true);
    if (h.timber) {
        const float e = end + 0.1f, w = 0.55f;
        for (const float s : {-1.0f, 1.0f})
            m.ink({{e, s * h.deep * 0.47f, 0}, {e, s * h.deep * 0.47f, h.tall}}, w, 0, 0);
        m.ink({{e, -h.deep / 2, h.tall}, {e, h.deep / 2, h.tall}}, w, 0, 0);
        m.ink({{e, -h.deep * 0.45f, h.tall * 0.1f}, {e, -h.deep * 0.2f, h.tall}}, w * 0.7f, 0, 0);
        m.ink({{e, h.deep * 0.45f, h.tall * 0.1f}, {e, h.deep * 0.2f, h.tall}}, w * 0.7f, 0, 0);
        m.ink({{-h.len / 2, front + 0.1f, h.tall * 0.5f}, {h.len / 2, front + 0.1f, h.tall * 0.5f}}, w * 0.7f, 0, 0);
    }
    if (h.chimney) {
        m.part();
        const float at = h.len * (m.chance(n + 90) < 0.5f ? -0.28f : 0.24f);
        m.box({at - 0.9f, 0.6f, h.tall}, {1.8f, 1.8f, h.roof + 2.2f}, kStone);
        m.part();
        m.box({at - 1.2f, 0.3f, h.tall + h.roof + 2.2f}, {2.4f, 2.4f, 0.8f}, kStone);
    }
    m.at({0, 0, 0});
}

void bush(Model& m, float x, float y, float r) {
    m.part();
    for (int i = 0; i < 8; ++i) {
        const float a = static_cast<float>(i) * 2.4f, d = i ? r * 0.72f : 0, q = r * (i ? 0.5f : 0.8f);
        m.ball({x + d * std::cos(a), y + d * std::sin(a),
                r * (i ? 0.45f + 0.75f * m.chance(i + static_cast<int>(x)) : 0.9f)},
               {q, q, q}, kLeaf, 0.2f);
    }
}

void roundTower(Model& m, V foot, float r, float h, float spire, Paint wall, Paint top) {
    m.part();
    m.drum(foot, r * 1.18f, r, h * 0.16f, wall);
    m.drum({foot.x, foot.y, foot.z + h * 0.16f}, r, r * 0.94f, h * 0.84f, wall, 20, false);
    m.part();
    const V up{foot.x, foot.y, foot.z + h};
    m.drum({up.x, up.y, up.z - r * 0.5f}, r * 0.94f, r * 1.22f, r * 0.5f, wall);
    m.drum(up, r * 1.22f, r * 1.22f, r * 0.5f, wall);
    m.part();
    if (spire > 0) {
        m.drum({up.x, up.y, up.z + r * 0.5f}, r, r, r * 0.4f, wall);
        m.part();
        m.cone({up.x, up.y, up.z + r * 0.8f}, r * 1.4f, spire, top, 14);
        m.ink({{up.x, up.y, up.z + r * 0.8f + spire}, {up.x, up.y, up.z + r * 0.8f + spire + 2.6f}}, 0.6f, 0);
    } else
        m.ringTeeth({up.x, up.y, up.z + r * 0.5f}, r * 1.2f, 9, r * 0.45f, wall);
    // Arrow slits.
    m.part();
    for (const float t : {0.42f, 0.72f}) {
        const float a = t < 0.5f ? 1.25f : 0.45f, d = r + 0.05f;
        const V o{foot.x + d * std::cos(a), foot.y + d * std::sin(a), foot.z + h * t},
            s{-std::sin(a) * 0.45f, std::cos(a) * 0.45f, 0};
        m.face({o - s + V{0, 0, 2.4f}, o + s + V{0, 0, 2.4f}, o + s, o - s}, kDark);
    }
}

void flag(Model& m, V foot, float h, Paint p) {
    m.ink({foot, {foot.x, foot.y, foot.z + h}}, 0.6f, 0);
    m.part();
    std::vector<Line> rows;
    for (const float z : {0.0f, 1.0f}) {
        Line row;
        for (int i = 0; i <= 8; ++i) {
            const float t = static_cast<float>(i) / 8, w = std::sin(t * 5) * 0.8f;
            row.push_back({foot.x + t * 5 + w * 0.3f, foot.y - t * 5 + w * 0.3f,
                           foot.z + h - z * (3.4f - 2.6f * t) - t * 1.1f + w * 0.5f});
        }
        rows.push_back(row);
    }
    m.sheet(rows, p);
}

void tree(Model& m, float x, float y, float h) {
    m.part();
    m.tube({{x, y, 0}, {x + 0.3f, y, h * 0.5f}}, {h * 0.07f, h * 0.05f}, kWood);
    m.part();
    const float r = h * 0.3f;
    for (int i = 0; i < 9; ++i) {
        const float a = static_cast<float>(i) * 2.4f, d = i ? r * 0.7f : 0, q = r * (i ? 0.55f : 0.85f);
        m.ball({x + d * std::cos(a), y + d * std::sin(a),
                h * 0.66f + r * (i ? m.chance(i + static_cast<int>(x * 3 + y)) * 1.1f - 0.45f : 0.1f)},
               {q, q, q}, kLeaf, 0.2f);
    }
}

void fir(Model& m, float x, float y, float h) {
    m.part();
    m.tube({{x, y, 0}, {x, y, h * 0.3f}}, {h * 0.05f, h * 0.05f}, kWood);
    const Paint green{Stuff::Leaf, 0x3f5a34};
    for (int i = 0; i < 3; ++i) {
        m.part();
        const auto t = static_cast<float>(i);
        m.cone({x, y, h * (0.16f + 0.25f * t)}, h * (0.24f - 0.055f * t), h * (0.42f - 0.02f * t), green, 9);
    }
}

void boulder(Model& m, V at, float r, int n, Paint p) {
    m.part();
    m.ball({at.x, at.y, at.z + r * 0.25f},
           {r * (0.9f + 0.5f * m.chance(n)), r * (0.8f + 0.4f * m.chance(n + 300)),
            r * (0.75f + 0.4f * m.chance(n + 600))},
           p, 0.5f);
}

void wall(Model& m, V from, V to, const std::vector<float>& tops, float thick, Paint p) {
    m.part();
    const V d = to - from, side = unit(V{-d.y, d.x, 0}) * (thick / 2);
    const std::size_t n = std::max<std::size_t>(tops.size(), 2);
    const auto at = [&](std::size_t i, float s, bool up) {
        const V a = from + d * (static_cast<float>(i) / static_cast<float>(n - 1)) + side * s;
        return V{a.x, a.y, a.z + (up ? tops[std::min(i, tops.size() - 1)] : 0)};
    };
    for (std::size_t i = 0; i + 1 < n; ++i) {
        for (const float s : {-1.0f, 1.0f})
            m.face({at(i, s, false), at(i + 1, s, false), at(i + 1, s, true), at(i, s, true)}, p);
        m.face({at(i, -1, true), at(i + 1, -1, true), at(i + 1, 1, true), at(i, 1, true)}, p);
    }
    for (const std::size_t i : {std::size_t{0}, n - 1})
        m.face({at(i, -1, true), at(i, 1, true), at(i, 1, false), at(i, -1, false)}, p);
}

void battlements(Model& m, V from, V to, float height, float thick, Paint p) {
    wall(m, from, to, {height}, thick, p);
    const V d = to - from;
    const float len = std::sqrt(dot(d, d));
    const V along = d * (1 / len), side = unit(V{-d.y, d.x, 0});
    const int n = std::max(1, static_cast<int>(len / 3.2f));
    for (int i = 0; i < n; ++i)
        for (const float s : {-1.0f, 1.0f}) {
            const V a = from + along * (len * (static_cast<float>(i) + 0.5f) / static_cast<float>(n)) +
                        side * (s * (thick / 2 - 0.4f)) + V{0, 0, height};
            const V u = along * 0.85f, v = side * 0.4f, z{0, 0, 1.5f};
            const V k[4] = {a - u - v, a + u - v, a + u + v, a - u + v};
            for (int j = 0; j < 4; ++j) m.face({k[j] + z, k[(j + 1) % 4] + z, k[(j + 1) % 4], k[j]}, p);
            m.face({k[0] + z, k[1] + z, k[2] + z, k[3] + z}, p);
        }
}

void ground(Model& m, float span, const std::function<float(float, float)>& height,
            const std::function<Paint(V)>& paint) {
    const std::size_t w = 2 * static_cast<std::size_t>(span) + 1;
    std::vector<V> grid;
    grid.reserve(w * w);
    for (std::size_t i = 0; i < w; ++i)
        for (std::size_t j = 0; j < w; ++j) {
            const float x = static_cast<float>(i) - span, y = static_cast<float>(j) - span;
            grid.push_back({x, y, height(x, y)});
        }
    m.part();
    for (std::size_t i = 0; i + 1 < w; ++i)
        for (std::size_t j = 0; j + 1 < w; ++j) {
            const V a = grid[i * w + j], b = grid[(i + 1) * w + j], c = grid[(i + 1) * w + j + 1],
                    d = grid[i * w + j + 1];
            if (std::max({a.z, b.z, c.z, d.z}) < 0) continue;
            const Paint p = paint((a + c) * 0.5f);
            for (const Line& l : {Line{a, b, c}, Line{a, c, d}}) { // only what stands above the ground
                Line cut;
                for (std::size_t k = 0; k < 3; ++k) {
                    const V from = l[k], to = l[(k + 1) % 3];
                    if (from.z >= 0) cut.push_back(from);
                    if ((from.z < 0) != (to.z < 0)) cut.push_back(from + (to - from) * (from.z / (from.z - to.z)));
                }
                if (cut.size() > 2) m.face(cut, p);
            }
        }
}

void crates(Model& m, float x, float y, float z, int n) {
    for (int i = 0; i < 4; ++i) {
        const int row = i / 2;
        const float a = x + 2.6f * static_cast<float>(i % 2), b = y + 2.4f * static_cast<float>(row);
        m.part();
        if (m.chance(n + i) < 0.5f)
            m.box({a, b, z}, {2, 2, 1.9f}, {Stuff::Wood, 0xa27a4c});
        else
            m.drum({a + 1, b + 1, z}, 0.95f, 0.95f, 2.2f, kWood, 12);
    }
}

} // namespace dnd::stamps
