// Small, simple stamps to build larger things from (#261): their list, and the pieces of ranges, cliffs and forests.
// They're made to be placed close together, the lower ones in front.

#include "core/stamp_pieces.h"

#include "core/stamp_parts.h"
#include "core/stamps.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace dnd::stamps {

namespace {

constexpr float kPi = 3.14159265f;
constexpr Paint kSnow{Stuff::Plain, 0xe9edf0};

// To the right in the picture, towards the viewer, and up.
V spot(float side, float front, float z) { return {(side + front) * 0.7071f, (front - side) * 0.7071f, z}; }

// A peak of few, flat sides: a ridge and a hollow in turn. `cut` takes its top off.
void simplePeak(Model& m, V at, float r, float h, int n, Paint stone, float snow, float cut = 0) {
    constexpr int kSides = 10;
    const std::vector<float> levels = {0, 0.32f, 0.66f, 1 - cut};
    const auto corner = [&](std::size_t level, int side) {
        const int s = side % kSides, k = n * 100 + s;
        const float t = levels[level], a = 2 * kPi * (static_cast<float>(s) + 0.5f * m.chance(k)) / kSides;
        const float shrink = std::pow(1 - t, 1.12f) * (s % 2 ? 0.70f : 1.06f) *
                             (0.84f + 0.3f * m.chance(k + 20 + 11 * static_cast<int>(level)));
        const float up = t * (level == 1 || level == 2 ? 0.88f + 0.22f * m.chance(k + 60) : 1.0f);
        return V{at.x + r * shrink * std::cos(a), at.y + r * shrink * std::sin(a), at.z + h * up};
    };
    m.part();
    for (std::size_t i = 0; i + 1 < levels.size(); ++i)
        for (int s = 0; s < kSides; ++s) {
            const Paint& p = i + 2 == levels.size() && snow > 0 ? kSnow : stone;
            m.face({corner(i, s), corner(i, s + 1), corner(i + 1, s + 1)}, p);
            m.face({corner(i, s), corner(i + 1, s + 1), corner(i + 1, s)}, p);
        }
    for (int s = 0; s < kSides; ++s) // short strokes down the sides
        for (int i = 0; i < 2; ++i) {
            const int k = n * 40 + s * 2 + i;
            const float across = 0.25f + 0.5f * m.chance(k), from = 0.1f + 0.4f * m.chance(k + 300),
                        to = from + 0.25f + 0.2f * m.chance(k + 600);
            const auto on = [&](float t) { // on the side between two corners, from the second level down to the first
                const V a = corner(2, s), b = corner(2, s + 1), c = corner(1, s), d = corner(1, s + 1);
                const V up = a + (b - a) * across, low = c + (d - c) * across;
                return up + (low - up) * t + V{0, 0, 0.4f};
            };
            m.ink({on(from), on((from + to) / 2) + V{0.3f, -0.3f, 0}, on(to)}, 0.45f, 0.8f);
        }
    for (int s = 0; s < kSides; s += 2) // the ridges
        m.ink(
            {corner(levels.size() - 1, s) + V{0, 0, 0.3f}, corner(2, s) + V{0, 0, 0.3f}, corner(1, s) + V{0, 0, 0.3f}},
            0.8f, 0.75f);
}

void rangePeak(Model& m, std::uint32_t color, int variant) {
    const Paint stone = mainOf(Stuff::Rock, color);
    if (variant == 0) simplePeak(m, {0, 0, 0}, 21, 42, 1, stone, 1);
    if (variant == 1) simplePeak(m, {0, 0, 0}, 24, 34, 2, stone, 0);
    if (variant == 2) simplePeak(m, {0, 0, 0}, 18, 48, 3, stone, 1);
    if (variant == 3) {
        simplePeak(m, spot(9, -5, 0), 19, 38, 4, stone, 1);
        simplePeak(m, spot(-12, 5, 0), 16, 25, 5, stone, 0);
    }
}

void foothills(Model& m, std::uint32_t color, int variant) {
    const Paint stone = mainOf(Stuff::Rock, color);
    if (variant == 0) simplePeak(m, {0, 0, 0}, 17, 15, 11, stone, 0);
    if (variant == 1) {
        simplePeak(m, spot(9, -4, 0), 14, 15, 12, stone, 0);
        simplePeak(m, spot(-10, 3, 0), 13, 11, 13, stone, 0);
    }
    if (variant == 2) {
        simplePeak(m, spot(0, -5, 0), 14, 16, 14, stone, 0);
        simplePeak(m, spot(-17, 1, 0), 11, 10, 15, stone, 0);
        simplePeak(m, spot(16, 3, 0), 12, 9, 16, stone, 0);
    }
}

void smallHill(Model& m, std::uint32_t color, int variant) {
    const Paint grass = mainOf(Stuff::Plain, color);
    const auto mound = [&](float side, float front, float r, float h) {
        m.part();
        std::vector<Line> rows;
        for (int i = 0; i <= 8; ++i) {
            const float t = static_cast<float>(i) / 8;
            Line row;
            for (int j = 0; j <= 24; ++j) {
                const float a = 2 * kPi * static_cast<float>(j % 24) / 24;
                row.push_back(spot(side + r * t * std::cos(a), front + r * 0.75f * t * std::sin(a),
                                   h * (0.5f + 0.5f * std::cos(t * kPi))));
            }
            rows.push_back(row);
        }
        m.sheet(rows, grass);
    };
    if (variant == 0) mound(0, 0, 24, 15);
    if (variant == 1) mound(8, -4, 20, 15), mound(-13, 4, 17, 10);
    if (variant == 2) mound(0, 0, 29, 10);
}

void smallRock(Model& m, std::uint32_t color, int variant) {
    const Paint stone = mainOf(Stuff::Rock, color);
    if (variant == 0) boulder(m, {0, 0, 0}, 9, 3, stone);
    if (variant == 1) boulder(m, spot(5, -2, 0), 7.5f, 5, stone), boulder(m, spot(-7, 4, 0), 5, 6, stone);
    if (variant == 2) simplePeak(m, {0, 0, 0}, 9, 24, 31, stone, 0, 0.12f);
}

// A cliff along a line seen from above, with a lip of paler rock on top. `tall` follows the line.
void cliffAlong(Model& m, const std::vector<V>& line, Paint stone, int n) {
    std::vector<V> foot, top, brow, back; // each `z` is how tall it is there
    for (std::size_t i = 0; i < line.size(); ++i) {
        const V &a = line[i ? i - 1 : 0], &b = line[std::min(i + 1, line.size() - 1)];
        const float dx = b.x - a.x, dy = b.y - a.y, d = std::hypot(dx, dy), ox = -dy / d,
                    oy = dx / d; // towards the viewer
        const float out = 5.5f * (m.chance(n + static_cast<int>(i)) - 0.5f), z = line[i].z;
        foot.push_back(spot(line[i].x + ox * (out + 2.6f), line[i].y + oy * (out + 2.6f), 0));
        top.push_back(spot(line[i].x + ox * out, line[i].y + oy * out,
                           z * (0.95f + 0.08f * m.chance(n + 40 + static_cast<int>(i)))));
        brow.push_back(spot(line[i].x + ox * (out - 5), line[i].y + oy * (out - 5), top.back().z + 0.8f));
    }
    m.part();
    for (std::size_t i = 0; i + 1 < foot.size(); ++i) {
        m.face({top[i], top[i + 1], foot[i + 1]}, stone);
        m.face({top[i], foot[i + 1], foot[i]}, stone);
    }
    m.part();
    const Paint lip{Stuff::Plain, 0xa89b84};
    for (std::size_t i = 0; i + 1 < top.size(); ++i) {
        m.face({brow[i], brow[i + 1], top[i + 1]}, lip);
        m.face({brow[i], top[i + 1], top[i]}, lip);
    }
}

void cliff(Model& m, std::uint32_t color, int variant) {
    const Paint stone = mainOf(Stuff::Rock, color);
    constexpr float kTall = 22;
    std::vector<V> line;
    const auto straight = [&](float from, float to) {
        for (float s = from; s < to - 2; s += 3.5f + 5 * m.chance(static_cast<int>(s) + 200 + variant * 60))
            line.push_back({s, 0, kTall});
        line.push_back({to, 0, kTall});
    };
    if (variant == 0) straight(-25, 25);
    if (variant == 1) straight(-12.5f, 12.5f);
    if (variant == 2 || variant == 3) { // bends away from the viewer, or towards them
        straight(-20, -5);
        const float way = variant == 2 ? -1.0f : 1.0f;
        for (int i = 1; i <= 7; ++i) {
            const float a = static_cast<float>(i) / 7 * kPi * 0.42f;
            line.push_back({-5 + 26 * std::sin(a), way * 26 * (1 - std::cos(a)), kTall});
        }
    }
    if (variant == 4) // sinks into the ground
        for (int i = 0; i <= 8; ++i)
            line.push_back({-20 + 5 * static_cast<float>(i), 0, kTall * std::sqrt(1 - static_cast<float>(i) / 8.4f)});
    cliffAlong(m, line, stone, variant * 50);
}

// Falling water, to put on a cliff.
void falls(Model& m, std::uint32_t color, int variant) {
    const Paint water = mainOf(Stuff::Plain, ((color >> 1) & 0x7f7f7f) + 0x7f7f7f), foam{Stuff::Plain, 0xeef5f0};
    const float half = variant == 1 ? 9.0f : 4.5f, tall = variant == 2 ? 44.0f : 23.0f;
    const auto at = [&](float s, float t) {
        return spot(s * half * (1 + 0.15f * t) + 0.5f * std::sin(t * 9 + s * 3),
                    2.6f + 3.4f * std::sqrt(t) - 5 * std::max(0.0f, 0.1f - t) * 10,
                    tall * (1 - std::max(0.0f, t - 0.1f) / 0.9f));
    };
    m.part();
    std::vector<Line> rows;
    for (int i = 0; i <= 12; ++i) {
        Line row;
        for (int j = 0; j <= 8; ++j) row.push_back(at(static_cast<float>(j) / 4 - 1, static_cast<float>(i) / 12));
        rows.push_back(row);
    }
    m.sheet(rows, water);
    const int strands = variant == 1 ? 7 : 4;
    for (int i = 0; i < strands; ++i) {
        const float s = -0.78f + 1.56f * static_cast<float>(i) / static_cast<float>(strands - 1),
                    from = 0.12f + 0.25f * m.chance(i), to = 0.65f + 0.3f * m.chance(i + 20);
        Line l;
        for (int k = 0; k <= 6; ++k)
            l.push_back(at(s, from + (to - from) * static_cast<float>(k) / 6) + V{0.4f, 0.4f, 0.2f});
        m.ink(l, i % 2 ? 1.3f : 0.6f, 0.5f, i % 2 ? 0xffffffu : 0u);
    }
    m.part();
    const int n = variant == 1 ? 8 : 5;
    for (int i = 0; i < n; ++i) {
        const float s = -1.25f + 2.5f * static_cast<float>(i) / static_cast<float>(n - 1),
                    r = 2 + 1.5f * m.chance(i + 40);
        m.ball(spot(s * half, 7.5f + 1.5f * m.chance(i + 50), r * 0.35f), {r, r, r * 0.8f}, foam);
    }
}

// A crown of few, large clusters.
void crown(Model& m, V at, float r, Paint leaf, int n) {
    m.part();
    m.ball(at, {r * 0.85f, r * 0.85f, r * 0.8f}, leaf, 0.1f);
    for (int i = 0; i < 5; ++i) {
        const float a = 0.5f + 1.257f * static_cast<float>(i) + 0.5f * m.chance(n + i),
                    q = r * (0.5f + 0.12f * m.chance(n + i + 9));
        m.ball({at.x + r * 0.55f * std::cos(a), at.y + r * 0.55f * std::sin(a),
                at.z + r * (0.4f * m.chance(n + i + 18) - 0.2f)},
               {q, q, q}, leaf, 0.1f);
    }
}

void roundTree(Model& m, std::uint32_t color, int variant) {
    const Paint leaf = mainOf(Stuff::Leaf, color);
    const float tall = variant == 1 ? 17.0f : 12.0f, r = variant == 2 ? 12.0f : 9.5f;
    m.part();
    m.tube({{0, 0, 0}, {0, 0, tall}}, {2.2f, 1.5f}, kWood);
    crown(m, {0, 0, tall + r * 0.5f}, r, leaf, variant * 40);
    if (variant == 1) crown(m, spot(0, 0, tall + r * 1.45f), r * 0.62f, leaf, 25);
}

void firTree(Model& m, std::uint32_t color, int variant) {
    const Paint leaf = mainOf(Stuff::Leaf, color);
    if (variant == 0) fir(m, 0, 0, 36, leaf);
    if (variant == 1) fir(m, 0, 0, 27, leaf);
    if (variant == 2) { // slim, in one piece
        m.part();
        m.tube({{0, 0, 0}, {0, 0, 8}}, {1.5f}, kWood);
        m.part();
        m.drum({0, 0, 5}, 5.2f, 6.2f, 5, leaf, 12, false);
        m.cone({0, 0, 10}, 6.2f, 28, leaf, 12);
    }
}

void palm(Model& m, std::uint32_t color, int variant) {
    const Paint leaf = mainOf(Stuff::Plain, color);
    const auto one = [&](V foot, float h, float lean, int n) {
        const V top = foot + spot(lean, 0, h);
        m.part();
        m.tube(bend({foot, foot + spot(lean * 0.25f, 0, h * 0.5f), top}, 6), {1.7f, 1.1f}, kWood);
        for (int i = 0; i < 7; ++i) {
            const float a = 0.3f + 2 * kPi * static_cast<float>(i) / 7 + 0.3f * m.chance(n + i),
                        len = 11 + 2 * m.chance(n + i + 9);
            const V out{std::cos(a), std::sin(a), 0}, side{-out.y, out.x, 0};
            std::vector<Line> rows;
            for (int k = 0; k <= 6; ++k) {
                const float t = static_cast<float>(k) / 6, w = 2.7f * std::sin(kPi * (0.12f + 0.84f * t));
                const V mid = top + out * (len * t) + V{0, 0, 4.2f * std::sin(t * 2.6f) - 6.5f * t * t};
                rows.push_back({mid - side * w - V{0, 0, w * 0.5f}, mid, mid + side * w - V{0, 0, w * 0.5f}});
            }
            m.part();
            m.sheet(rows, leaf);
        }
    };
    if (variant == 0) one({0, 0, 0}, 25, 5, 0);
    if (variant == 1) one(spot(-3, -2, 0), 27, -7, 30), one(spot(3, 2, 0), 19, 7, 60);
}

void bareTree(Model& m, std::uint32_t color, int variant) {
    const Paint bark = mainOf(Stuff::Plain, color);
    m.part();
    const float lean = variant ? -4.0f : 3.0f;
    m.tube(bend({{0, 0, 0}, spot(lean * 0.2f, 0, 10), spot(lean, 0, 21), spot(lean * 0.6f, 0, 32)}, 5),
           {2.8f, 1.9f, 1.3f, 0.3f}, bark);
    struct Arm {
        float from, side, front, up;
    };
    const std::vector<Arm> arms =
        variant ? std::vector<Arm>{{12, 13, 1, 22}, {16, -15, 0, 26}, {21, 7, 3, 31}}
                : std::vector<Arm>{{11, -12, 2, 23}, {15, 14, 0, 26}, {20, -5, -3, 33}, {9, 8, 4, 17}};
    for (const Arm& a : arms) {
        const float base = lean * std::min(1.0f, a.from / 21);
        const V from = spot(base * 0.8f, 0, a.from),
                knee = spot(base + (a.side - base) * 0.6f, a.front, a.from + (a.up - a.from) * 0.35f),
                to = spot(a.side, a.front, a.up);
        m.tube(bend({from, knee, to}, 5), {1.3f, 0.9f, 0.2f}, bark);
        m.tube({knee, knee + spot(a.side * 0.35f, 0, 1.5f)}, {0.7f, 0.15f}, bark);
    }
}

// The tops of many trees, to fill a forest with: single trees go around its edge.
void treetops(Model& m, std::uint32_t color, int variant) {
    const Paint leaf = mainOf(Stuff::Leaf, color);
    int n = 0;
    for (int row = 0; row < 3; ++row)
        for (int i = 0; i < 4 - (row == 1 ? 0 : 1); ++i) {
            const float side = (static_cast<float>(i) - (row == 1 ? 1.5f : 1.0f)) * 14 + 3 * (m.chance(++n) - 0.5f),
                        front = (static_cast<float>(row) - 1) * 12 + 3 * (m.chance(++n) - 0.5f);
            const V at = spot(side, front, 0);
            if (variant)
                fir(m, at.x, at.y, 25 + 9 * m.chance(++n), leaf);
            else
                crown(m, {at.x, at.y, 8 + 3 * m.chance(++n)}, 8.8f, leaf, n * 7);
        }
}

} // namespace

const std::vector<Stamp>& pieces() {
    constexpr float kFew = 0.4f; // of the surfaces' lines
    static const std::vector<Stamp> all = {
        {"rangepeak", "Range peak", 4, 0x857d74, rangePeak, {false, 4, 0.4f, 1, 0, 0.75f}, nullptr},
        {"foothills", "Foothills", 3, 0x857d74, foothills, {false, 3, 0.4f, 1, 0, 0.75f}, nullptr},
        {"smallhill", "Small hill", 3, 0x83934a, smallHill, {false, 3, 0.3f, 1, 0, kFew}, nullptr},
        {"smallrock", "Rock", 3, 0x8f877a, smallRock, {false, 1, 0.6f, 1, 0, kFew}, nullptr},
        {"cliff", "Cliff", 5, 0x8b8377, cliff, {false, 1.5f, 0.3f, 1, 0, kFew}, nullptr},
        {"falls", "Falls", 3, 0x4f9ab4, falls, {false, 0, 0, 0.8f, 0, kFew}, nullptr},
        {"roundtree", "Tree", 3, 0x5c7330, roundTree, {false, 0, 0.7f, 1, 0, kFew}, nullptr},
        {"firtree", "Fir", 3, 0x3f5a34, firTree, {false, 0, 0.7f, 1, 0, kFew}, nullptr},
        {"palm", "Palm", 2, 0x6d8438, palm, {false, 0, 0.7f, 0.8f, 0, kFew}, nullptr},
        {"baretree", "Bare tree", 2, 0x7a6552, bareTree, {false, 0, 0.7f, 0.9f, 0, kFew}, nullptr},
        {"treetops", "Treetops", 2, 0x52692e, treetops, {false, 0, 0.5f, 1, 0, kFew}, nullptr},
        {"piecehouse", "House", 4, 0xa8482a, pieceHouse, {false, 0, 0.7f, 1, 0, kFew}, nullptr},
        {"piecetower", "Wall tower", 3, 0x4f6296, pieceTower, {false, 0, 0.7f, 1, 0, kFew}, nullptr},
        {"piecewall", "Wall", 3, 0xb5a792, pieceWall, {false, 0, 0.6f, 1, 0, kFew}, nullptr},
        {"piecegate", "Gate", 2, 0xb5a792, pieceGate, {false, 0, 0.7f, 1, 0, kFew}, nullptr},
        {"bridge", "Bridge", 2, 0xa89a82, pieceBridge, {false, 0, 0, 1, 2, kFew}, nullptr},
        {"pier", "Pier", 4, 0x9a7449, piecePier, {false, 0, 0, 1, 2, kFew}, nullptr},
    };
    return all;
}

} // namespace dnd::stamps
