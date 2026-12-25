// The stamps themselves, as models (#261). Sizes in units; a stamp is about 100 wide.

#include "core/stamp_model.h"

#include "core/world_paint_piece.h"

#include <algorithm>
#include <cmath>

namespace dnd::stamps {

namespace {

constexpr float kPi = 3.14159265f;
const Paint kStone{Stuff::Stone, 0xb5a792}, kPlaster{Stuff::Plaster, 0xd9c49c}, kWood{Stuff::Wood, 0x7a5334},
    kDark{Stuff::Dark, 0x2a1c14}, kSlate{Stuff::Tiles, 0x5f6f8c}, kThatch{Stuff::Thatch, 0xb08a3c},
    kBrown{Stuff::Tiles, 0x8c5a34}, kLeaf{Stuff::Leaf, 0x5a6b2c};

// An opening on a wall: `x` along it from the left, standing on `z`. Round at the top when `round`.
// `side` 0 looks along y (towards the left of the picture), 1 along x (towards the right).
void opening(Model& m, int side, float wall, float x, float z, float w, float h, bool round, Paint p = kDark) {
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

struct House {
    float x, y; // the middle of its floor
    float turn; // 0: its long side to the left; a quarter turn: its gable to the left
    float len, deep, tall, roof;
    Paint top, wall;
    bool timber, chimney;
};

void house(Model& m, const House& h, int n) {
    m.at({h.x, h.y, 0}, h.turn);
    const V c{-h.len / 2, -h.deep / 2, 0};
    m.gable(c, {h.len, h.deep, h.tall}, h.roof, 0.9f, h.wall, h.top);
    const bool turned = std::fabs(h.turn) > 0.7f;
    const Paint glow{Stuff::Dark, 0x3a2a1c};
    // The two walls that show: a long side and a gable end. Turned a quarter, they're the other ones.
    const float front = h.deep / 2, end = turned ? -h.len / 2 - 0.24f : h.len / 2;
    opening(m, 0, front, h.len * 0.16f, 0, 1.7f, 3.2f, true);
    for (const float t : {-0.3f, 0.36f})
        if (h.len > 9) opening(m, 0, front, h.len * t, h.tall * 0.45f, 1.1f, 1.5f, false, glow);
    if (turned) // seen from the other side
        for (const float t : {-0.28f, 0.0f, 0.28f})
            opening(m, 0, -front - 0.24f, h.len * t, h.tall * 0.4f, 1.1f, 1.6f, false, glow);
    opening(m, 1, end, 0, h.tall * 0.85f, 1.2f, 1.8f, false, glow);
    opening(m, 1, end, -h.deep * 0.12f, 0, 1.8f, 3.3f, true);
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

Paint mainOf(Stuff s, std::uint32_t c) { return {s, c, true}; }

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

} // namespace

// A market town: gabled houses crowded around a church.
void townModel(Model& m, std::uint32_t color) {
    const Paint red = mainOf(Stuff::Tiles, color);
    const float q = kPi / 2;
    const House all[] = {
        {-38, -12, q, 11, 8, 6, 6, kSlate, kPlaster, false, false},
        {13, -39, q, 11, 8, 6, 6, kThatch, kPlaster, false, false},
        {-27, -15, 0, 14, 10, 7, 7.5f, kBrown, kPlaster, true, true},
        {-10, -29, q, 13, 10, 8, 7, red, kPlaster, false, true},
        {-32, 5, q, 13, 10, 7.5f, 7, red, kPlaster, true, false},
        {11, -25, 0, 15, 10, 7, 7, kSlate, kPlaster, true, true},
        {-20, 23, 0, 14, 11, 8, 8, red, kPlaster, true, true},
        {27, -9, q, 14, 10, 8, 7.5f, red, kPlaster, false, true},
        {-2, 27, q, 14, 10, 7, 7, kBrown, kPlaster, true, false},
        {16, 20, 0, 15, 11, 8.5f, 8, red, kPlaster, true, true},
        {33, 7, q, 11, 9, 6.5f, 6.5f, kThatch, kPlaster, false, false},
        {6, 37, q, 9, 8, 5.5f, 5.5f, kThatch, kPlaster, false, false},
    };
    int n = 0;
    for (const House& h : all) house(m, h, n++);
    // The church: a nave with a square tower and a tall spire.
    m.at({0, 0, 0});
    m.gable({-4, -7, 0}, {20, 12, 12}, 9, 0.8f, kStone, kSlate);
    for (const float x : {1.0f, 6.0f, 11.0f}) opening(m, 0, 5, x, 4, 1.7f, 6, true);
    opening(m, 1, 16, -1, 0, 3.2f, 6, true);
    m.part();
    m.block({-13, -7, 0}, {11, 11, 27}, 0.5f, kStone);
    m.part();
    m.box({-13.2f, -7.2f, 26}, {11.4f, 11.4f, 1.6f}, kStone);
    for (const float s : {0.0f, 1.0f}) {
        opening(m, static_cast<int>(s), s == 0 ? 3.75f : -2.35f, s == 0 ? -9.2f : -3.2f, 18.5f, 1.8f, 5, true);
        opening(m, static_cast<int>(s), s == 0 ? 3.75f : -2.35f, s == 0 ? -5.8f : 0.2f, 18.5f, 1.8f, 5, true);
    }
    m.part();
    m.at({-7.5f, -1.5f, 27.6f}, kPi / 4);
    m.cone({0, 0, 0}, 8.6f, 22, kSlate, 4);
    m.at({0, 0, 0});
    m.ink({{-7.5f, -1.5f, 49}, {-7.5f, -1.5f, 53}}, 0.8f, 0);
    bush(m, -24, 37, 3);
    bush(m, 33, 21, 3.2f);
    bush(m, -40, -6, 3);
    bush(m, 24, -22, 3);
    bush(m, -17, 8, 3.6f);
    bush(m, -21, 3, 2.6f);
}

// A castle: a curtain wall with round towers, a gatehouse and a keep.
void castleModel(Model& m, std::uint32_t color) {
    const Paint red = mainOf(Stuff::Tiles, color);
    const float s = 25;
    const auto wall = [&](V c, V size) {
        m.part();
        m.box(c, size, kStone);
        m.teeth(c, size, 1.9f, 1.9f, kStone);
    };
    roundTower(m, {-s, -s, 0}, 6, 25, 14, kStone, red);
    wall({-s, -s - 1.6f, 0}, {2 * s, 3.2f, 14});
    wall({-s - 1.6f, -s, 0}, {3.2f, 2 * s, 14});
    // Keep and hall.
    m.part();
    m.block({-15, -15, 0}, {19, 19, 33}, 0.8f, kStone);
    m.part();
    m.box({-15.6f, -15.6f, 31}, {20.2f, 20.2f, 3}, kStone);
    m.teeth({-15.6f, -15.6f, 31}, {20.2f, 20.2f, 3}, 2.1f, 2.2f, kStone);
    for (const float z : {14.0f, 22.0f})
        for (const float t : {-10.5f, -1.0f}) {
            opening(m, 0, 3.6f, t, z, 1.5f, 4, true);
            opening(m, 1, 3.6f, t, z, 1.5f, 4, true);
        }
    roundTower(m, {4, -14, 26}, 3.6f, 13, 10, kStone, red);
    m.at({0, 0, 0});
    m.gable({6, -12, 0}, {14, 15, 11}, 8, 0.8f, kPlaster, red);
    m.gable({-14, 7, 0}, {18, 9, 9}, 6, 0.8f, kPlaster, red);
    roundTower(m, {s, -s, 0}, 6, 25, 14, kStone, red);
    roundTower(m, {-s, s, 0}, 6, 25, 14, kStone, red);
    wall({s - 1.6f, -s, 0}, {3.2f, 2 * s, 14});
    wall({-s, s - 1.6f, 0}, {2 * s, 3.2f, 14});
    // The gatehouse, in the wall on the left.
    m.part();
    m.box({-7.5f, s - 4, 0}, {15, 9, 19}, kStone);
    m.teeth({-7.5f, s - 4, 0}, {15, 9, 19}, 1.9f, 2, kStone);
    opening(m, 0, s + 5, 0, 0, 6.4f, 9.5f, true);
    m.part();
    for (int i = -1; i <= 1; ++i)
        m.ink({{static_cast<float>(i) * 1.7f, s + 5.3f, 0}, {static_cast<float>(i) * 1.7f, s + 5.3f, 9}}, 0.5f, 0,
              0x8c6a44);
    for (const float x : {-4.6f, 4.6f}) opening(m, 0, s + 5, x, 12, 1.1f, 3, true);
    roundTower(m, {s, s, 0}, 6.4f, 27, 15, kStone, red);
    flag(m, {s, s, 0}, 27 + 5.1f + 15 + 7, red);
    flag(m, {-s, s, 0}, 25 + 4.8f + 14 + 7, red);
    // Rocks at the foot.
    for (int i = 0; i < 14; ++i) {
        m.part();
        const float t = m.chance(i) * 2 - 1, r = 1.2f + 1.6f * m.chance(i + 40);
        const V c = i % 2 ? V{t * s, s + 3.5f, 0} : V{s + 3.5f, t * s, 0};
        if (i % 2 && std::fabs(t) < 0.4f) continue;
        m.ball(c, {r * 1.3f, r, r}, {Stuff::Rock, 0x8f877a}, 0.5f);
    }
}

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

// A dragon on the wing, coming down towards the viewer: head low on the left, wings spread, tail trailing.
void dragonModel(Model& m, std::uint32_t color) {
    const auto blend = [&](std::uint32_t to, float t, float f) { // towards another color, then lighter or darker
        std::uint32_t out = 0;
        for (int s = 16; s >= 0; s -= 8) {
            const auto a = static_cast<float>(color >> s & 255), b = static_cast<float>(to >> s & 255);
            out |= static_cast<std::uint32_t>(std::clamp((a + (b - a) * t) * f, 0.0f, 255.0f)) << s;
        }
        return out;
    };
    const std::uint32_t pale = blend(0xe8c98c, 0.78f, 1);
    const Paint skin{Stuff::Skin, color, true, pale}, limb{Stuff::Skin, color, true},
        web = mainOf(Stuff::Web, blend(0xd9a066, 0.36f, 0.98f)),
        dark = mainOf(Stuff::Skin, blend(0x3a2018, 0.35f, 0.9f)), bone{Stuff::Plain, 0xe9dcb8},
        mouth{Stuff::Plain, 0x7a2a24};
    m.at({0, 0, 0}, 0.5f);
    // x to its side, y forwards, z up.
    const Line spine = bend({{-13, -62, 40},
                             {-2, -66, 31},
                             {9, -60, 22},
                             {13, -49, 16},
                             {10, -37, 16},
                             {5, -24, 21},
                             {1, -11, 26},
                             {0, 0, 28},
                             {0, 9, 30},
                             {-1, 17, 36},
                             {-3, 22, 44},
                             {-5, 29, 48},
                             {-7, 37, 45}},
                            8);
    const std::vector<float> thick{0.35f, 0.8f, 1.4f, 2.0f, 2.8f, 4.2f, 5.2f, 6.6f, 6.2f, 4.2f, 3.3f, 3.0f, 2.8f};
    const auto wing = [&](float s) {
        // The far wing is lifted, the near one swept down, so that both show their full width.
        const bool far = s < 0;
        const V root{3.5f * s, 6, 32}, elbow{15 * s, -1, far ? 43.0f : 36.0f}, wrist{27 * s, 11, far ? 56.0f : 38.0f},
            hip{2.5f * s, -17, 25};
        // Each finger bows outwards; the last one is the edge along the body.
        const auto finger = [&](V knuckle, V tip, float bow) {
            return bend({wrist, wrist + (knuckle - wrist) * 0.5f + V{0, bow * 0.4f, 1.2f}, knuckle,
                         knuckle + (tip - knuckle) * 0.5f + V{0.8f * s, bow * 0.3f, 0}, tip},
                        4);
        };
        const float h[8] = {far ? 61.0f : 35.0f, far ? 56.0f : 22.0f, far ? 56.0f : 33.0f, far ? 47.0f : 19.0f,
                            far ? 51.0f : 32.0f, far ? 38.0f : 19.0f, far ? 46.0f : 31.0f, far ? 30.0f : 21.0f};
        const Line fingers[] = {
            finger({46 * s, 13, h[0]}, {68 * s, -4, h[1]}, 3), finger({43 * s, -1, h[2]}, {60 * s, -25, h[3]}, 3),
            finger({35 * s, -8, h[4]}, {43 * s, -37, h[5]}, 2), finger({26 * s, -8, h[6]}, {23 * s, -38, h[7]}, 1)};
        const auto point = [](const Line& l, float t) {
            const float q = std::clamp(t, 0.0f, 1.0f) * static_cast<float>(l.size() - 1);
            const std::size_t i = std::min(static_cast<std::size_t>(q), l.size() - 2);
            return l[i] + (l[i + 1] - l[i]) * (q - static_cast<float>(i));
        };
        Line inner;
        for (int i = 0; i <= 16; ++i) { // elbow to hip
            const float t = static_cast<float>(i) / 16;
            inner.push_back(elbow + (hip - elbow) * t);
        }
        // The arm's skin in front of the elbow.
        m.part();
        std::vector<Line> front;
        for (int i = 0; i <= 8; ++i) {
            const float t = static_cast<float>(i) / 8;
            const V a = V{1.5f * s, 13, 32} + (wrist - V{1.5f * s, 13, 32}) * t - V{0, std::sin(kPi * t) * 4.5f, 0};
            const V b = t < 0.5f ? root + (elbow - root) * (t * 2) : elbow + (wrist - elbow) * (t * 2 - 1);
            front.push_back({a, b});
        }
        m.sheet(front, web);
        // The great panels, billowing up between the fingers and cut in a curve at the edge.
        m.part();
        for (int f = 0; f < 4; ++f) {
            const Line &a = fingers[f], &b = f < 3 ? fingers[f + 1] : inner;
            std::vector<Line> rows;
            for (int i = 0; i <= 14; ++i) {
                const float t = static_cast<float>(i) / 14;
                Line row;
                for (int j = 0; j <= 14; ++j) {
                    const float q = static_cast<float>(j) / 14,
                                in = 1 - (f < 3 ? 0.17f : 0.24f) * std::pow(std::max(0.0f, std::sin(kPi * q)), 0.8f);
                    V v = point(a, t * in) * (1 - q) + point(b, t * in) * q;
                    v.z += std::sin(kPi * q) * std::sin(kPi * std::min(1.0f, t * 0.8f + 0.1f)) * 3.6f;
                    row.push_back(v);
                }
                rows.push_back(row);
            }
            m.sheet(rows, web);
            for (const float q : {0.3f, 0.66f}) { // folds
                Line fold;
                for (int i = 4; i <= 12; ++i)
                    fold.push_back(rows[static_cast<std::size_t>(i)][static_cast<std::size_t>(q * 14)] + V{0, 0, 0.3f});
                m.ink(fold, 0.32f, 0.9f);
            }
        }
        if (s < 0) { // the elbow's inside edge meets the back
            m.part();
            m.sheet({{elbow, root}, {hip, V{1 * s, -4, 30}}}, web);
        }
        for (const Line& f : fingers) {
            m.part();
            m.tube(f, {1.25f, 1.0f, 0.75f, 0.5f, 0.12f}, limb);
        }
        m.part();
        m.tube(bend({root + V{-1.5f * s, 0, -2}, root + V{4 * s, -3, 4}, elbow,
                     elbow + (wrist - elbow) * 0.4f + V{0, -0.6f, 0}, wrist}),
               {4.4f, 3.4f, 2.2f, 2.5f, 1.5f}, limb);
        m.part();
        m.tube(bend({wrist, wrist + V{1.5f * s, 4, 2}, wrist + V{3.5f * s, 6.5f, 0.5f}}), {1.1f, 0.7f, 0.1f}, bone);
    };
    const auto leg = [&](V hip, V knee, V heel, V toe, float r, float s) {
        m.part();
        m.tube(bend({hip, (hip + knee) * 0.5f + V{0.8f * s, 0, 0}, knee, (knee + heel) * 0.5f, heel}),
               {r, r * 1.05f, r * 0.62f, r * 0.42f, r * 0.36f}, limb);
        const V d = toe - heel, side = unit(cross(d, {0, 0, 1}));
        for (const float a : {-0.75f, 0.0f, 0.75f}) {
            const V k = heel + d * 0.55f + side * (a * r * 0.55f) + V{0, 0, 0.6f}, e = heel + d + side * (a * r * 1.1f);
            m.part();
            m.tube({heel, k, e}, {r * 0.34f, r * 0.27f, r * 0.2f}, limb);
            m.part();
            m.tube(bend({e, e + d * 0.22f + V{0, 0, 0.2f}, e + d * 0.38f - V{0, 0, 1.4f}}),
                   {r * 0.2f, r * 0.13f, 0.05f}, bone);
        }
    };
    wing(-1);
    for (const float s : {-1.0f, 1.0f}) {
        leg({3.6f * s, -13, 24}, {8.5f * s, -6, 16}, {8 * s, -17, 11}, {8.6f * s, -13, 5.5f}, 3.7f, s);
        leg({4.2f * s, 7, 26}, {8.5f * s, 3, 19}, {8.4f * s, 12, 14}, {8.8f * s, 16, 10}, 2.7f, s);
    }
    // The blade at the tail's end.
    {
        const V a = spine.front(), along = unit(spine[0] - spine[5]), side = unit(cross(along, {0.7f, 0.7f, 0.6f}));
        m.part();
        for (const float s : {-1.0f, 1.0f})
            m.face({a - along * 2.0f, a + side * (4.0f * s) - along * 0.5f, a + side * (2.9f * s) + along * 4,
                    a + along * 11},
                   limb);
    }
    m.part();
    m.tube(spine, thick, skin, 1.04f);
    for (std::size_t i = 4; i + 4 < spine.size(); i += 3) { // a crest from the tail to the head
        const float t =
            static_cast<float>(i) / static_cast<float>(spine.size() - 1) * static_cast<float>(thick.size() - 1);
        const std::size_t k = static_cast<std::size_t>(t);
        const float r = thick[k] + (thick[std::min(k + 1, thick.size() - 1)] - thick[k]) * (t - static_cast<float>(k));
        const V d = unit(spine[i + 1] - spine[i - 1]), up = unit(cross(cross(d, {0, 0, 1}), d)),
                a = spine[i] + up * (r * 0.9f);
        const float tall = 1.3f + r * 0.36f;
        m.part();
        m.face({a + d * 1.5f, a - d * 1.2f, a - d * 2.0f + up * tall}, dark);
    }
    // The head, a little turned to the light, jaws open.
    const V n = spine.back(), fwd = unit({-0.42f, 1, -0.42f}), left = unit(cross({0, 0, 1}, fwd)),
            up = cross(fwd, left);
    const auto h = [&](float f, float l, float u) { return n + (fwd * f + left * l + up * u) * 1.25f; };
    m.part(); // lower jaw and tongue
    m.tube(bend({h(-1, 0, -1.6f), h(4, 0, -4.0f), h(9, 0, -6.0f), h(12.5f, 0, -6.4f)}), {2.8f, 2.5f, 1.9f, 0.7f},
           {Stuff::Skin, blend(0, 0, 0.92f), true, pale}, 0.55f);
    m.part();
    m.tube(bend({h(2, 0, -1.6f), h(7, 0, -3.6f), h(11, 0, -4.4f)}), {1.7f, 1.5f, 0.5f}, mouth, 0.4f);
    m.part(); // skull and snout
    m.tube(bend({h(-3.5f, 0, -0.2f), h(0, 0, 1.0f), h(4, 0, 1.2f), h(8, 0, 0.1f), h(12, 0, 0.0f), h(14.6f, 0, -0.9f)}),
           {2.8f, 4.3f, 4.1f, 2.7f, 2.5f, 1.2f}, limb, 0.78f);
    for (const float s : {-1.0f, 1.0f}) {
        m.part(); // brow
        m.tube(bend({h(1, 2.4f * s, 2.6f), h(4.5f, 2.7f * s, 3.0f), h(7.6f, 1.6f * s, 1.7f)}), {0.9f, 1.1f, 0.3f},
               dark);
        m.part();
        m.ball(h(5.2f, 2.75f * s, 1.5f), {1.15f, 1.15f, 0.95f}, {Stuff::Plain, 0xffcf3f});
        m.part(); // nostril
        m.ball(h(13.2f, 1.2f * s, 1.3f), {0.75f, 0.75f, 0.6f}, dark);
        m.part(); // horns, long and curved
        m.tube(bend({h(-0.5f, 1.8f * s, 2.6f), h(-5, 3.2f * s, 5.6f), h(-10.5f, 4.4f * s, 6.4f),
                     h(-15.5f, 4.4f * s, 9.2f)}),
               {1.55f, 1.25f, 0.85f, 0.1f}, bone);
        for (const float u : {0.4f, -1.8f}) { // cheek spikes
            m.part();
            m.tube({h(-0.5f, 3.0f * s, u), h(-5.0f, 5.2f * s, u + 0.3f)}, {1.0f, 0.08f}, bone);
        }
        for (int i = 0; i < 4; ++i) {
            const float f = 6.8f + 2.1f * static_cast<float>(i), long_ = i == 3 ? 2.2f : 1.5f;
            m.part();
            m.tube({h(f, 1.7f * s, -1.3f), h(f + 0.2f, 1.6f * s, -1.3f - long_)}, {0.5f, 0.05f}, bone);
            if (i < 3)
                m.tube({h(f - 0.6f, 1.5f * s, -4.7f - 0.35f * static_cast<float>(i)),
                        h(f - 0.6f, 1.5f * s, -3.3f - 0.35f * static_cast<float>(i))},
                       {0.45f, 0.05f}, bone);
        }
    }
    wing(1);
    m.at({0, 0, 0});
}

} // namespace dnd::stamps
