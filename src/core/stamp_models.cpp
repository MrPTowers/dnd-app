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

// A two-masted ship under sail, heeling a little.
void shipModel(Model& m, std::uint32_t color) {
    m.at({0, 0, 0}, kPi / 2);
    const Paint hull{Stuff::Wood, 0x96663e}, canvas = mainOf(Stuff::Cloth, color), red{Stuff::Cloth, 0xa83a2c},
                                             trim{Stuff::Wood, 0xa87a44};
    // The bow points along +x: right and towards the viewer.
    const auto rib = [](float t, float s) { // t 0 stern .. 1 bow; s 0 rail .. 1 keel
        const float beam = 10.5f * std::pow(std::max(0.0f, std::sin(kPi * (0.24f + 0.76f * t))), 0.62f);
        const float rail = 11 + 9 * std::pow(std::fabs(t - 0.52f) / 0.5f, 2.0f) + (t < 0.24f ? 3.5f : 0);
        const float x = -34 + 68 * t + (1 - s) * (t - 0.4f) * 9;
        return V{x, beam * std::sqrt(std::max(0.0f, 1 - s * s * 0.72f)), rail * (1 - s) - 1.5f * s};
    };
    for (const float side : {1.0f, -1.0f}) {
        m.part();
        std::vector<Line> rows;
        for (int i = 0; i <= 8; ++i) {
            Line row;
            for (int j = 0; j <= 30; ++j) {
                V a = rib(static_cast<float>(j) / 30, static_cast<float>(i) / 8);
                a.y *= side;
                row.push_back(a);
            }
            rows.push_back(row);
        }
        m.sheet(rows, hull);
        m.part(); // the rail
        Line rail;
        for (int j = 0; j <= 30; ++j) {
            V a = rib(static_cast<float>(j) / 30, 0);
            a.y *= side;
            rail.push_back(a);
        }
        m.tube(rail, {0.9f}, trim);
        Line wale;
        for (int j = 0; j <= 30; ++j) {
            V a = rib(static_cast<float>(j) / 30, 0.42f);
            a.y = (a.y + 0.2f) * side;
            wale.push_back(a);
        }
        m.tube(wale, {0.55f}, trim);
        if (side < 0)
            for (int j = 0; j < 6; ++j) {
                m.part();
                const V a = rib(0.26f + 0.1f * static_cast<float>(j), 0.24f);
                m.box({a.x - 0.9f, -a.y - 0.5f, a.z - 0.8f}, {1.8f, 0.8f, 1.6f}, kDark);
            }
    }
    m.part(); // the deck, the stern's end wall and its cabin
    std::vector<Line> deck(2);
    for (int j = 0; j <= 30; ++j) {
        V a = rib(static_cast<float>(j) / 30, 0.16f);
        deck[0].push_back(a);
        a.y = -a.y;
        deck[1].push_back(a);
    }
    m.sheet(deck, {Stuff::Wood, 0x9b7548});
    m.part();
    Line end;
    for (int i = 0; i <= 6; ++i) end.push_back(rib(0, static_cast<float>(i) / 6));
    for (int i = 6; i >= 0; --i) {
        V a = rib(0, static_cast<float>(i) / 6);
        a.y = -a.y;
        end.push_back(a);
    }
    m.face(end, hull);
    // Masts, yards and sails, set across the ship and filled towards the bow.
    const Paint spar{Stuff::Wood, 0x5d4029};
    const auto mast = [&](float x, float tall, const std::vector<std::pair<float, float>>& sails, float width) {
        m.part();
        m.tube({{x, 0, 8}, {x, 0, tall}}, {1.1f, 0.6f}, spar);
        float w = width;
        for (const auto& [top, foot] : sails) {
            const float half = w / 2;
            m.part();
            m.tube({{x + 1.4f, -half - 1.6f, top}, {x + 1.4f, half + 1.6f, top}}, {0.5f, 0.8f, 0.5f}, spar);
            m.part();
            // Turned a little, so that the sail shows its face.
            std::vector<Line> rows;
            for (int i = 0; i <= 10; ++i) {
                const float t = static_cast<float>(i) / 10;
                Line row;
                for (int j = 0; j <= 14; ++j) {
                    const float s = static_cast<float>(j) / 7 - 1;
                    const float belly = std::sin(kPi * std::min(1.0f, t * 0.86f + 0.06f)) * (1 - s * s * 0.55f);
                    row.push_back({x + 2 + belly * w * 0.24f, s * half * (1 + 0.14f * t),
                                   top - (top - foot) * (t - 0.09f * (1 - s * s) * t)});
                }
                rows.push_back(row);
            }
            m.sheet(rows, canvas);
            for (int j = 1; j < 5; ++j) { // seams
                Line seam;
                for (const Line& r : rows) seam.push_back(r[static_cast<std::size_t>(j * 14 / 5)] + V{0.2f, 0, 0});
                m.ink(seam, 0.28f, 0);
            }
            w *= 0.76f;
        }
    };
    mast(-14, 58, {{39, 20}, {53, 40.5f}}, 27);
    mast(9, 66, {{45, 18}, {61, 46.5f}}, 31);
    // Bowsprit, two jibs and the stays.
    m.part();
    m.tube({{33, 0, 18}, {53, 0, 28}}, {1.0f, 0.5f}, spar);
    for (const float k : {0.0f, 1.0f}) {
        m.part();
        const V top{14 + 3 * k, 0, 50 - 14 * k}, tack{51 - 10 * k, 0, 27.5f - 4 * k}, clew{26 + 3 * k, -8, 20.5f};
        std::vector<Line> rows;
        for (int i = 0; i <= 8; ++i) {
            const float t = static_cast<float>(i) / 8;
            const V a = top + (tack - top) * t, b = top + (clew - top) * t;
            Line row;
            for (int j = 0; j <= 8; ++j) {
                const float s = static_cast<float>(j) / 8;
                V q = a + (b - a) * s;
                q.y -= std::sin(kPi * s) * t * 3.4f;
                row.push_back(q);
            }
            rows.push_back(row);
        }
        m.sheet(rows, canvas);
    }
    m.ink({{9, 0, 64}, {53, 0, 28}}, 0.4f, 0);
    m.ink({{-14, 0, 57}, {-33, 0, 24}}, 0.4f, 0);
    m.ink({{9, 0, 64}, {-14, 0, 50}}, 0.35f, 0);
    for (const float x : {-14.0f, 9.0f})
        for (const float d : {-3.0f, 0.0f, 3.0f}) m.ink({{x, 0, 42}, {x + d - 3, -9.6f, 13}}, 0.35f, 0);
    // Water breaking along the hull.
    for (int k = 0; k < 3; ++k)
        for (const float side : {1.0f, -1.0f}) {
            Line foam;
            for (int j = 0; j <= 20; ++j) {
                const float t = static_cast<float>(j) / 20;
                V a = rib(0.03f + 0.99f * (1 - t), 0.86f);
                a.y = side * (a.y - 0.2f + (1.6f + 1.6f * t) * static_cast<float>(k) +
                              std::sin(t * 19 + static_cast<float>(k)) * 0.7f);
                a.x += 3 - 5 * static_cast<float>(k) * t;
                a.z = 0;
                foam.push_back(a);
            }
            m.ink(foam, k == 0 ? 2.4f : 0.9f, 0.75f, k == 0 ? 0xeef5f0 : 0xc4dcda);
        }
    m.at({0, 0, 0});
    flag(m, {0, -14, 57}, 5.5f, red);
    flag(m, {0, 9, 65}, 5.5f, red);
}

} // namespace dnd::stamps
