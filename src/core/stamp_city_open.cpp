// Open spaces for city maps (#263): fountains, statues, wells, gardens, fields, arenas, wagons and street trees.

#include "core/stamp_city_parts.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace dnd::stamps {

namespace {
constexpr float kPi = 3.14159265f;
constexpr Paint kSoil{Stuff::Plain, 0x8f6a45}, kPath{Stuff::Plain, 0xcdb98f}, kHedge{Stuff::Leaf, 0x55702f},
    kLawn{Stuff::Plain, 0x8aa353}, kSand{Stuff::Plain, 0xd8c08a};

void cityFountain(Model& m, std::uint32_t color, int variant) {
    const Paint stone = mainOf(Stuff::Stone, color);
    if (variant == 1) { // a small square one against a wall of its own
        m.part();
        m.box({-8, -7, 0}, {16, 14, 1}, kStone);
        m.part();
        m.box({-6.4f, -3, 1}, {12.8f, 9, 3}, stone);
        m.part();
        m.box({-5.2f, -1.8f, 4.05f}, {10.4f, 6.6f, 0.01f}, kWater);
        m.part();
        m.box({-6.4f, -5.4f, 1}, {12.8f, 2.6f, 9}, stone);
        m.at({0, -4.1f, 0}, 0);
        m.gable({-6.8f, -1.6f, 10}, {13.6f, 3.2f, 0.6f}, 2.4f, 0.4f, stone, stone);
        m.at({0, 0, 0});
        for (const float x : {-2.8f, 2.8f})
            m.ink({{x, -2.6f, 7}, {x, -1, 6.4f}, {x, -0.4f, 4.2f}}, 0.8f, 0.2f, 0xcfe6ea);
        return;
    }
    m.part();
    m.drum({0, 0, 0}, 12, 12, 1, kStone, 24);
    m.part();
    m.drum({0, 0, 1}, 9.6f, 9.8f, 3, stone, 24, false);
    m.part();
    m.drum({0, 0, 4}, 9.8f, 9.8f, 0.01f, stone, 24);
    m.part();
    m.drum({0, 0, 4.05f}, 8.4f, 8.4f, 0.01f, kWater, 24);
    m.part();
    m.drum({0, 0, 4}, 1.8f, 1.3f, 6, stone, 14, false);
    m.part();
    m.drum({0, 0, 9.4f}, 1.6f, 4.6f, 1.8f, stone, 20);
    m.part();
    m.drum({0, 0, 11.25f}, 3.8f, 3.8f, 0.01f, kWater, 20);
    m.part();
    m.drum({0, 0, 11.2f}, 0.9f, 0.6f, 3.4f, stone, 12);
    m.ball({0, 0, 15}, {1.3f, 1.3f, 1.3f}, stone);
    for (int i = 0; i < 6; ++i) { // water falling
        const float a = kPi / 3 * static_cast<float>(i) + 0.3f, c = std::cos(a), s = std::sin(a);
        m.ink({{c * 4.6f, s * 4.6f, 11}, {c * 5.4f, s * 5.4f, 9}, {c * 5.8f, s * 5.8f, 4.4f}}, 0.6f, 0.2f, 0xcfe6ea);
    }
}

void cityStatue(Model& m, std::uint32_t color, int variant) {
    const Paint stone = mainOf(Stuff::Plain, color);
    m.part();
    m.box({-7, -7, 0}, {14, 14, 1.2f}, kStone);
    m.part();
    m.box({-4.6f, -4.6f, 1.2f}, {9.2f, 9.2f, 1.2f}, kStone);
    if (variant == 2) { // a tall needle of stone
        m.part();
        m.block({-3, -3, 2.4f}, {6, 6, 24}, 1, stone);
        m.part();
        m.at({0, 0, 0}, kPi / 4);
        m.cone({0, 0, 26.4f}, 2.9f, 4, stone, 4);
        m.at({0, 0, 0});
        return;
    }
    m.part();
    m.block({-3.4f, -3.4f, 2.4f}, {6.8f, 6.8f, 7}, 0.4f, kStone);
    const float foot = 9.4f;
    if (variant == 0) { // a knight, sword up
        for (const float x : {-1.1f, 1.1f}) {
            m.part();
            m.tube({{x, 0, foot}, {x * 0.8f, 0, foot + 5}}, {0.95f, 1.1f}, stone);
        }
        m.part();
        m.tube({{0, 0, foot + 4.6f}, {0, 0, foot + 9.4f}}, {1.7f, 2.1f}, stone);
        m.ball({0, 0, foot + 11.6f}, {1.35f, 1.35f, 1.6f}, stone);
        m.part();
        m.tube({{1.8f, 0, foot + 9}, {4, 1.2f, foot + 10.6f}, {4.2f, 1.6f, foot + 13}}, {0.8f}, stone);
        m.part();
        m.tube({{4.2f, 1.6f, foot + 12.4f}, {4.2f, 1.6f, foot + 21}}, {0.7f, 0.35f}, stone);
        m.part();
        m.ball({-2.8f, 1.5f, foot + 6.6f}, {2, 0.7f, 2.6f}, stone); // the shield
        return;
    }
    // Someone wise in a long robe, with a staff.
    m.part();
    m.drum({0, 0, foot}, 3, 1.7f, 9.6f, stone, 16);
    m.ball({0, 0, foot + 9.4f}, {2, 1.6f, 1.2f}, stone);
    m.ball({0, 0, foot + 11.8f}, {1.4f, 1.4f, 1.6f}, stone);
    m.part();
    m.tube({{1.6f, 0, foot + 8.6f}, {4, -0.6f, foot + 8}}, {0.8f}, stone);
    m.part();
    m.tube({{4.4f, -0.8f, foot - 0.4f}, {4.4f, -0.8f, foot + 14.4f}}, {0.55f}, stone);
    m.ball({4.4f, -0.8f, foot + 15}, {1.1f, 1.1f, 1.1f}, stone);
}

void cityWell(Model& m, std::uint32_t color, int variant) {
    m.part();
    m.drum({0, 0, 0}, 7.4f, 7.4f, 0.8f, kStone, 20);
    m.part();
    m.drum({0, 0, 0.8f}, 4.8f, 4.8f, 3.6f, kStone, 18);
    m.part();
    m.drum({0, 0, 4.45f}, 3.5f, 3.5f, 0.01f, variant ? kWater : kDark, 18);
    if (variant == 0) { // under a little roof
        for (const float x : {-4.6f, 4.6f}) post(m, x, 0, 11, 1.3f);
        m.part();
        m.tube({{-4.6f, 0, 8.6f}, {4.6f, 0, 8.6f}}, {0.8f}, kWood);
        m.ink({{0, 0.9f, 8.6f}, {0, 0.9f, 5}}, 0.45f, 0);
        m.gable({-6, -4, 10.4f}, {12, 8, 0.6f}, 4.6f, 0.9f, kWood, mainOf(Stuff::Tiles, color));
        return;
    }
    // Open, with a beam to lift the bucket.
    const Paint beam = mainOf(Stuff::Wood, color);
    m.part();
    m.box({-9.2f, -1, 0}, {2, 2, 12}, beam);
    m.part();
    m.tube({{-15, 0, 8.6f}, {1, 0, 16}}, {1, 0.7f}, beam);
    m.part();
    m.box({-17, -1.6f, 6.4f}, {3.4f, 3.2f, 3}, kStone);
    m.ink({{1, 0, 15.8f}, {1, 0, 7.4f}}, 0.5f, 0);
    m.part();
    m.drum({1, 0, 5}, 1, 1.3f, 2.2f, kWood, 12);
}

void hedge(Model& m, float x0, float y0, float x1, float y1) {
    m.part();
    m.block({x0, y0, 0}, {x1 - x0, y1 - y0, 3}, 0.3f, kHedge);
}

void flat(Model& m, float x0, float y0, float x1, float y1, float z, Paint p) {
    m.part();
    m.box({x0, y0, 0}, {x1 - x0, y1 - y0, z}, p);
}

void flowers(Model& m, float x0, float y0, float x1, float y1, std::uint32_t color, int seed) {
    m.part();
    m.box({x0, y0, 0}, {x1 - x0, y1 - y0, 0.9f}, kLeaf);
    int n = seed * 40;
    for (float x = x0 + 1.3f; x < x1 - 0.6f; x += 2.6f)
        for (float y = y0 + 1.3f; y < y1 - 0.6f; y += 2.6f, ++n)
            m.ball({x + m.chance(n) - 0.5f, y + m.chance(n + 700) - 0.5f, 1.2f}, {0.95f, 0.95f, 0.7f},
                   {Stuff::Plain, color}, 0.2f);
}

void bench(Model& m, float x, float y, float turn) {
    m.at({x, y, 0}, turn);
    m.part();
    m.box({-3, -1, 0}, {6, 2, 1.7f}, {Stuff::Wood, 0xa57f55});
    m.at({0, 0, 0});
}

void pond(Model& m, float x, float y, float r, float flatter) {
    Line in, out;
    for (int i = 0; i < 24; ++i) {
        const float a = kPi / 12 * static_cast<float>(i),
                    k = r * (1 + 0.1f * std::sin(2 * a + 1) + 0.05f * std::sin(3 * a));
        in.push_back({x + k * std::cos(a), y + flatter * k * std::sin(a), 0.7f});
        out.push_back({x + (k + 1.6f) * std::cos(a), y + (flatter * k + 1.6f) * std::sin(a), 0.6f});
    }
    m.part();
    m.face(out, kStone);
    m.part();
    m.face(in, kWater);
    m.ink({{x - 3, y + 1, 0.8f}, {x, y + 1.7f, 0.8f}, {x + 3, y + 1, 0.8f}}, 0.5f, 0.8f, 0xcfe6ea);
}

void cityGarden(Model& m, std::uint32_t color, int variant) {
    if (variant == 0) { // formal: hedges around, two paths across, beds between them
        flat(m, -20, -20, 20, 20, 0.4f, kPath);
        for (const float s : {-1.0f, 1.0f})
            for (const float t : {-1.0f, 1.0f}) {
                hedge(m, s > 0 ? 3.0f : -20.0f, t > 0 ? 17.6f : -20.0f, s > 0 ? 20.0f : -3.0f, t > 0 ? 20.0f : -17.6f);
                hedge(m, s > 0 ? 17.6f : -20.0f, t > 0 ? 3.0f : -17.6f, s > 0 ? 20.0f : -17.6f, t > 0 ? 17.6f : -3.0f);
                const float x = s > 0 ? 5.6f : -14.8f, y = t > 0 ? 5.6f : -14.8f;
                flowers(m, x, y, x + 9.2f, y + 9.2f, s * t > 0 ? color : 0xe3c24a, static_cast<int>(s + 2 * t + 4));
            }
        m.part();
        m.drum({0, 0, 0.4f}, 4.4f, 4.4f, 1.8f, kStone, 20);
        m.part();
        m.drum({0, 0, 2.25f}, 3.3f, 3.3f, 0.01f, kWater, 20);
        return;
    }
    if (variant == 1) { // a park: a pond, trees and benches
        flat(m, -24, -17, 24, 17, 0.4f, kLawn);
        m.part();
        const auto path = [](float x) { return 7.5f + 2.6f * std::sin(x / 9); };
        for (float x = -24; x < 23.5f; x += 2)
            m.face({{x, path(x), 0.5f},
                    {x + 2, path(x + 2), 0.5f},
                    {x + 2, path(x + 2) + 4.4f, 0.5f},
                    {x, path(x) + 4.4f, 0.5f}},
                   kPath);
        pond(m, 5, -5, 8.6f, 0.72f);
        tree(m, -17, -10, 14);
        tree(m, -7, -12, 11);
        tree(m, 19, -11, 13);
        tree(m, -19, 1.4f, 10);
        bush(m, 20, 3, 2.2f);
        bench(m, -5, 4.4f, 0);
        flowers(m, 8, 12.6f, 19, 16, color, 3);
        return;
    }
    // A small walled one, an apple tree in its corner.
    flat(m, -13, -11, 13, 11, 0.4f, kLawn);
    const Paint stone{Stuff::Stone, 0xb5a792};
    wall(m, {-13, -11, 0}, {13, -11, 0}, {4}, 1.4f, stone);
    for (const float x : {-13.0f, 13.0f}) wall(m, {x, -11, 0}, {x, 11, 0}, {4}, 1.4f, stone);
    wall(m, {-13, 11, 0}, {-2.6f, 11, 0}, {4}, 1.4f, stone);
    wall(m, {2.6f, 11, 0}, {13, 11, 0}, {4}, 1.4f, stone);
    flat(m, -1.6f, -4, 1.6f, 11.6f, 0.6f, kPath);
    flowers(m, 4, -1, 11, 8.6f, color, 5);
    flowers(m, -11, 2, -4, 8.6f, 0xe3c24a, 6);
    tree(m, 7, -6, 12);
    bench(m, -5, -7.4f, 0);
}

void cityField(Model& m, std::uint32_t color, int variant) {
    const float x = 24, y = 17;
    flat(m, -x, -y, x, y, 0.3f, kSoil);
    if (variant == 0) { // grain in rows, and some of it cut
        const Paint grain = mainOf(Stuff::Thatch, color);
        for (int i = 0; i < 8; ++i) {
            m.part();
            const float at = -y + 1 + 4 * static_cast<float>(i);
            m.block({-x + 1, at, 0.3f}, {i > 4 ? x - 4 : 2 * x - 2, 3.2f, 2.8f}, 0.4f, grain);
        }
        for (int i = 0; i < 6; ++i) { // sheaves
            m.part();
            const float sx = 4 + 7.6f * static_cast<float>(i % 3), sy = i < 3 ? 6.4f : 12.6f;
            m.drum({sx, sy, 0.3f}, 1.7f, 0.9f, 2.4f, grain, 10, false);
            m.drum({sx, sy, 2.7f}, 0.9f, 1.9f, 1.8f, grain, 10);
        }
        return;
    }
    if (variant == 1) { // vegetables, each row its own
        static constexpr std::uint32_t kRows[] = {0x7d9440, 0x9aa84c, 0x5f7a35, 0xb8763a, 0x7d9440, 0x8a4a5c};
        for (int row = 0; row < 6; ++row) {
            m.part();
            const float at = -y + 1.6f + 5.4f * static_cast<float>(row);
            m.box({-x + 1.4f, at, 0.3f}, {2 * x - 2.8f, 3.4f, 0.5f}, {Stuff::Plain, 0x7a5636});
            for (int i = 0; i < 12; ++i)
                m.ball({-x + 4 + 3.65f * static_cast<float>(i), at + 1.7f, 1.4f},
                       {1.3f, 1.2f, 0.8f + 0.5f * m.chance(row * 20 + i)}, {Stuff::Leaf, row == 2 ? color : kRows[row]},
                       0.25f);
        }
        return;
    }
    flat(m, -x + 0.8f, -y + 0.8f, x - 0.8f, y - 0.8f, 0.5f, kLawn); // an orchard
    for (int i = 0; i < 12; ++i) {
        const float tx = -17.5f + 11.6f * static_cast<float>(i % 4),
                    ty = -11 + 11 * std::floor(static_cast<float>(i) / 4);
        tree(m, tx + m.chance(i) - 0.5f, ty + m.chance(i + 30) - 0.5f, 9.6f + 1.6f * m.chance(i + 60),
             {Stuff::Leaf, i % 3 == 1 ? 0x6b7d35U : 0x5a6b2cU});
    }
}

// Farmland in calm, flat pieces that fit together on a grid of 20 units: long and short fields, square ones and strips.
void cityFarmland(Model& m, std::uint32_t color, int variant) {
    const float x = variant == 2 ? 20 : 40, y = variant == 3 ? 10 : 20;
    const auto shade = [&](float by) {
        std::uint32_t out = 0;
        for (const int s : {0, 8, 16})
            out |= static_cast<std::uint32_t>(std::min(255.0f, static_cast<float>((color >> s) & 255) * by)) << s;
        return out;
    };
    const auto off = [&](int n) { return 0.7f + 1.6f * m.chance(n + variant * 31); };
    const V a{-x + off(1), -y + off(2), 0.2f}, b{x - off(3), -y + off(4), 0.2f}, c{x - off(5), y - off(6), 0.2f},
        d{-x + off(7), y - off(8), 0.2f};
    m.part();
    m.face({a, b, c, d}, mainOf(Stuff::Plain, color));
    const auto spot = [&](float s, float t, float z = 0.35f) { // across and down, 0 to 1
        V q = (a * (1 - s) + b * s) * (1 - t) + (d * (1 - s) + c * s) * t;
        q.z = z;
        return q;
    };
    const auto furrows = [&](bool across, float apart) {
        const float wide = across ? 2 * x : 2 * y;
        const int n = static_cast<int>(wide / apart);
        for (int i = 1; i < n; ++i) {
            const float at = (static_cast<float>(i) + 0.3f * (m.chance(i + 90) - 0.5f)) / static_cast<float>(n);
            Line line;
            for (int k = 0; k <= 8; ++k) {
                const float along = 0.02f + 0.96f * static_cast<float>(k) / 8,
                            bend = at + 0.012f * std::sin(along * 5 + static_cast<float>(variant));
                line.push_back(across ? spot(bend, along) : spot(along, bend));
            }
            m.ink(line, i % 3 == 0 ? 0.9f : 0.55f, 0.2f, shade(i % 2 ? 0.74f : 1.17f));
        }
    };
    if (variant == 5) { // a pasture, fenced, with tufts of grass
        for (int i = 0; i < 26; ++i) {
            const V q = spot(0.06f + 0.88f * m.chance(i + 200), 0.1f + 0.8f * m.chance(i + 240));
            for (const float s : {-0.7f, 0.0f, 0.7f})
                m.ink({q + V{s, -s, 0}, q + V{s * 1.8f, -s * 1.8f, 1.5f}}, 0.4f, 0.4f, shade(0.68f));
        }
        for (const auto& [from, to] : {std::pair{a, b}, std::pair{a, d}}) {
            m.ink({from + V{0, 0, 1.6f}, to + V{0, 0, 1.6f}}, 0.5f, 0, 0x5b4632);
            for (int i = 0; i <= 10; ++i) {
                const V q = from + (to - from) * (static_cast<float>(i) / 10);
                m.ink({q, q + V{0, 0, 2.4f}}, 0.6f, 0, 0x5b4632);
            }
        }
        return;
    }
    furrows(variant == 1, variant == 4 ? 5.0f : 3.2f);
    if (variant == 4) // cut, with the hay in stacks
        for (int i = 0; i < 7; ++i) {
            const V q =
                spot(0.1f + 0.13f * static_cast<float>(i) + 0.03f * m.chance(i), 0.2f + 0.62f * m.chance(i + 20));
            m.part();
            m.cone({q.x, q.y, 0.3f}, 2.1f, 3.6f, {Stuff::Thatch, shade(1.12f)}, 10);
        }
    if (variant == 0 || variant == 2) // a hedge at the back
        for (int i = 0; i < (variant == 2 ? 12 : 24); ++i) {
            const V q = a + (b - a) * ((static_cast<float>(i) + 0.5f) / (variant == 2 ? 12.0f : 24.0f));
            if (m.chance(i / 4 + 300) < 0.35f) continue;
            const float r = 1.5f + 0.9f * m.chance(i + 320);
            m.ball({q.x, q.y - 0.4f, r * 0.7f}, {r, r, r}, {Stuff::Leaf, i % 3 ? 0x4c5c2eU : 0x586734U}, 0.25f);
        }
}

// A ring of steps, seats or walls: each row is how far out and how high.
void ring(Model& m, const std::vector<std::pair<float, float>>& rows, Paint p) {
    std::vector<Line> lines;
    for (const auto& [r, z] : rows) {
        Line line;
        for (int i = 0; i <= 40; ++i) {
            const float a = kPi / 20 * static_cast<float>(i % 40);
            line.push_back({r * std::cos(a), r * std::sin(a), z});
        }
        lines.push_back(std::move(line));
    }
    m.part();
    m.sheet(lines, p, true);
}

// An arena that's still being built: its wall at every height, scaffolding, a crane and stone waiting to go up.
void arenaSite(Model& m, Paint stone) {
    static constexpr int kParts = 32; // static: MSVC wants it captured otherwise
    const auto at = [](float i, float r, float z) {
        const float a = kPi / 2 + 2 * kPi * i / static_cast<float>(kParts);
        return V{r * std::cos(a), r * std::sin(a), z};
    };
    const auto tall = [](int i) { // highest at the back, only its footing at the front
        static constexpr float kHigh[] = {1.5f, 1.5f, 1.5f, 3,  1.5f, 1.5f, 3,  3,  5,  5, 8, 8, 12, 15, 15, 15,
                                          15,   15,   15,   15, 15,   15,   12, 15, 12, 8, 8, 5, 5,  3,  3,  1.5f};
        return kHigh[i % kParts];
    };
    m.part();
    Line floor;
    for (int i = 0; i < kParts; ++i) floor.push_back(at(static_cast<float>(i), 33, 0.15f));
    m.face(floor, {Stuff::Plain, 0xa08660});
    for (int i = 0; i < kParts; ++i) {
        const auto k = static_cast<float>(i);
        const float h = tall(i);
        for (int row = 0; row < (h > 11 ? 3 : h > 7 ? 2 : 1); ++row) { // the seats behind it, as far as they are
            const float r = 33.6f - 4 * static_cast<float>(row), in = r - 4, z = h - 3.4f * static_cast<float>(row);
            m.part();
            m.face({at(k, r, z), at(k + 1, r, z), at(k + 1, in, z), at(k, in, z)}, stone);
            m.face({at(k, in, z), at(k + 1, in, z), at(k + 1, in, 0), at(k, in, 0)}, stone);
            m.face({at(k, r, 0), at(k + 1, r, 0), at(k + 1, r, z), at(k, r, z)}, stone);
            m.face({at(k, r, 0), at(k, in, 0), at(k, in, z), at(k, r, z)}, stone);
            m.face({at(k + 1, r, 0), at(k + 1, in, 0), at(k + 1, in, z), at(k + 1, r, z)}, stone);
        }
    }
    for (int i = 20; i < 26; ++i) { // scaffolding on the right, and on the left
        for (const int q : {i, i - 13}) {
            const auto k = static_cast<float>(q);
            const V foot = at(k, 37, 0), next = at(k + 1, 37, 0);
            m.ink({foot, foot + V{0, 0, 13}}, 0.9f, 0, 0x6b4f36);
            for (const float z : {5.0f, 10.0f}) {
                m.part();
                m.face({at(k, 34, z), at(k + 1, 34, z), at(k + 1, 37.4f, z), at(k, 37.4f, z)}, {Stuff::Wood, 0x9a7a55});
            }
            m.ink({foot, next + V{0, 0, 9.6f}}, 0.5f, 0, 0x6b4f36);
        }
    }
    m.part(); // the crane, in the middle
    m.box({-9, -9, 0}, {9, 9, 1.6f}, kWood);
    m.tube({{-4.5f, -4.5f, 1}, {-4.5f, -4.5f, 30}}, {1.3f, 0.9f}, kWood);
    m.part();
    m.tube({{-10, 1, 20}, {10, -19, 33}}, {0.9f, 0.7f}, kWood);
    m.ink({{-4.5f, -4.5f, 30}, {10, -19, 33}}, 0.6f, 0);
    m.ink({{10, -19, 33}, {10, -19, 18}}, 0.6f, 0);
    m.part();
    m.box({7.5f, -21.5f, 14}, {5, 5, 4}, stone);
    for (int i = 0; i < 9; ++i) { // stone blocks and planks
        m.part();
        const float x = 3 + 5.4f * static_cast<float>(i % 3), y = 5 + 5.4f * std::floor(static_cast<float>(i) / 3);
        m.box({x, y, 0}, {4.4f, 4.4f, i % 4 == 1 ? 6.0f : 3.4f}, stone);
    }
    for (int i = 0; i < 5; ++i) {
        m.part();
        m.box({-20, 8 + 1.8f * static_cast<float>(i), 0}, {14, 1.6f, 1.2f + 0.6f * static_cast<float>(i % 2)}, kWood);
    }
}

void cityArena(Model& m, std::uint32_t color, int variant) {
    const Paint stone = mainOf(Stuff::Stone, color);
    if (variant == 1) return arenaSite(m, stone);
    ring(m, {{34, 0}, {33.4f, 15}}, stone);
    ring(m, {{34.2f, 15}, {34.2f, 16}, {31.6f, 16}, {31.6f, 13}}, stone);
    for (int i = 0; i < 4; ++i) {
        const auto k = static_cast<float>(i);
        const float r = 31.6f - 3.4f * k, z = 13 - 2.4f * k;
        ring(m, {{r, z}, {r - 3.4f, z}, {r - 3.4f, z - 2.4f}}, stone);
    }
    ring(m, {{18, 3.4f}, {18, 0}}, {Stuff::Stone, 0x9a8a74});
    m.part();
    m.drum({0, 0, 0}, 18.2f, 18.2f, 1.2f, kSand, 40);
    for (int i = 0; i < 20; ++i) {
        m.at({0, 0, 0}, kPi / 10 * static_cast<float>(i));
        const bool gate = i % 10 == 0;
        hole(m, Front, 34, 0, 0, gate ? 6.4f : 4.2f, gate ? 9.0f : 6.4f, true, kDark);
        if (!gate) hole(m, Front, 33.7f, 0, 8.6f, 3.4f, 4.6f, true, kDark);
    }
    for (const float s : {-1.0f, 1.0f}) { // a dark way out to the sand at each end
        m.at({0, 0, 0}, s > 0 ? 0 : kPi);
        m.part();
        m.box({-3, 17.6f, 1.2f}, {6, 14, 6}, stone); // over the way out, across the lower seats
        m.part();
        m.face({{-2, 17.5f, 1.25f}, {2, 17.5f, 1.25f}, {2, 17.5f, 5}, {1, 17.5f, 6}, {-1, 17.5f, 6}, {-2, 17.5f, 5}},
               kDark);
    }
    m.at({0, 0, 0});
}

void cityPit(Model& m, std::uint32_t color, int) { // a ring of boards, benches along two sides
    m.part();
    m.drum({0, 0, 0}, 13.4f, 13.4f, 0.5f, kSand, 28);
    const Paint wood = mainOf(Stuff::Wood, color);
    for (int i = 0; i < 12; ++i) {
        if (i == 2) continue; // the way in
        const auto at = [](int k) {
            const float a = kPi / 6 * static_cast<float>(k) + kPi / 12;
            return V{14 * std::cos(a), 14 * std::sin(a), 0};
        };
        wall(m, at(i), at(i + 1), {4}, 1.1f, wood);
    }
    for (const float s : {-1.0f, 1.0f})
        for (int i = 0; i < 3; ++i) {
            m.part();
            const auto k = static_cast<float>(i);
            const float x = 16 + 3 * k;
            m.box({s > 0 ? x : -x - 3, -10, 0}, {3, 20, 2.4f + 2 * k}, wood);
        }
    m.part();
    m.box({-1, -1, 0}, {2, 2, 5}, kWood); // a post in the middle
}

void disc(Model& m, float x, float y, float r, float wide) { // a wheel, solid so it shows when it's small
    const Paint wood{Stuff::Plain, 0x94704a};
    Line near, far;
    for (int i = 0; i < 16; ++i) {
        const float a = kPi / 8 * static_cast<float>(i);
        near.push_back({x + wide / 2, y + r * std::cos(a), r + r * std::sin(a)});
        far.push_back({x - wide / 2, y + r * std::cos(a), r + r * std::sin(a)});
    }
    m.part();
    m.face(near, wood);
    m.face(far, wood);
    for (std::size_t i = 0; i < near.size(); ++i) {
        const std::size_t j = (i + 1) % near.size();
        m.face({near[i], near[j], far[j], far[i]}, wood);
    }
    for (const float side : {-1.0f, 1.0f}) {
        const float at = x + side * (wide / 2 + 0.1f);
        m.ink({{at, y - r * 0.8f, r}, {at, y + r * 0.8f, r}}, 0.4f, 0);
        m.ink({{at, y, r * 0.2f}, {at, y, r * 1.8f}}, 0.4f, 0);
    }
}

void cityWagon(Model& m, std::uint32_t color, int variant) {
    const float wide = 4.4f, back = variant == 1 ? 6.0f : 8.0f;
    if (variant == 1)
        for (const float s : {-1.0f, 1.0f}) disc(m, s * 5.4f, 0, 3.4f, 1);
    else
        for (const float s : {-1.0f, 1.0f})
            for (const float y : {-5.0f, 5.0f}) disc(m, s * 5.4f, y, 2.7f, 1);
    m.part();
    m.box({-wide, -back, 2.8f}, {2 * wide, 2 * back, 1}, kWood);
    for (const float s : {-1.0f, 1.0f}) { // the shafts
        m.part();
        m.tube({{s * 2, back, 3.2f}, {s * 2, back + 8, 2}}, {0.65f}, kWood);
    }
    if (variant == 0) { // covered with cloth
        std::vector<Line> rows;
        for (int i = 0; i <= 8; ++i) {
            Line row;
            const float y = -back - 0.6f + (2 * back + 1.2f) * static_cast<float>(i) / 8;
            const float swell = 1 + 0.05f * std::cos(static_cast<float>(i) * kPi);
            for (int j = 0; j <= 10; ++j) {
                const float a = kPi * static_cast<float>(j) / 10;
                row.push_back({5 * swell * std::cos(a), y, 5 + 7.4f * swell * std::sin(a)});
            }
            rows.push_back(std::move(row));
        }
        m.part();
        m.box({-wide - 0.3f, -back, 3.8f}, {2 * wide + 0.6f, 2 * back, 1.6f}, {Stuff::Wood, 0xa57f55});
        m.part();
        const Paint cloth = mainOf(Stuff::Cloth, color);
        m.sheet(rows, cloth);
        Line behind = rows.front();
        m.face(behind, kDark);
        m.face(rows.back(), kDark);
        for (std::size_t i = 2; i < 8; i += 2) {
            Line rib;
            for (const V& a : rows[i]) rib.push_back(a + V{0, 0, 0.1f});
            m.ink(rib, 0.4f, 0);
        }
        return;
    }
    const Paint side{Stuff::Wood, 0xa57f55};
    for (const float s : {-1.0f, 1.0f}) wall(m, {s * wide, -back, 3.8f}, {s * wide, back, 3.8f}, {2.2f}, 0.8f, side);
    for (const float s : {-1.0f, 1.0f}) wall(m, {-wide, s * back, 3.8f}, {wide, s * back, 3.8f}, {2.2f}, 0.8f, side);
    if (variant == 1) { // a hay cart
        m.part();
        m.ball({0, 0, 5}, {4.6f, 6, 4.8f}, {Stuff::Thatch, 0xc9a24a}, 0.12f);
        return;
    }
    // Goods: sacks and barrels.
    for (int i = 0; i < 5; ++i) {
        m.part();
        m.ball({i % 2 ? 1.9f : -1.9f, -5.6f + 2.2f * static_cast<float>(i), 5.4f}, {2, 1.9f, 1.8f},
               mainOf(Stuff::Cloth, color), 0.1f);
    }
    for (const float x : {-1.9f, 1.9f}) {
        m.part();
        m.drum({x, 5.4f, 3.8f}, 1.7f, 1.7f, 3.8f, kWood, 12);
    }
}

void cityTree(Model& m, std::uint32_t color, int variant) {
    const Paint leaf = mainOf(Stuff::Leaf, color);
    if (variant == 0) { // in a round bed of stone
        m.part();
        m.drum({0, 0, 0}, 4.6f, 4.6f, 1.6f, kStone, 18);
        m.part();
        m.drum({0, 0, 1.65f}, 3.5f, 3.5f, 0.01f, kSoil, 18);
        tree(m, 0, 0, 15, leaf);
        return;
    }
    if (variant == 1) { // tall and slim
        m.part();
        m.box({-3, -3, 0}, {6, 6, 1.4f}, kStone);
        m.part();
        m.tube({{0, 0, 1}, {0, 0, 6}}, {0.9f}, kWood);
        m.part();
        m.ball({0, 0, 13}, {3.5f, 3.5f, 9}, leaf, 0.16f);
        return;
    }
    // Two in a long bed, with a bench before them.
    m.part();
    m.box({-11, -3, 0}, {22, 6, 1.6f}, kStone);
    m.part();
    m.box({-10, -2, 1.62f}, {20, 4, 0.01f}, kSoil);
    for (const float x : {-6.2f, 6.2f}) tree(m, x, 0, 13, leaf);
    bush(m, 0, 0, 1.8f, leaf);
    bench(m, 0, 5.4f, 0);
}

} // namespace

const std::vector<Stamp>& cityOpen() {
    static const Model::Finish kSimple{false, 0, 0.7f, 1, 0, 0.75f, 20};
    static const Model::Finish kFlat{false, 0, 0.25f, 0.5f, 0, 0.6f, 6};
    static const std::vector<Stamp> all = {
        {"cityfountain", "Fountain", 2, 0x988e7f, cityFountain, kSimple, nullptr},
        {"citystatue", "Statue", 3, 0xa9a296, cityStatue, kSimple, nullptr},
        {"citywell", "Well", 2, 0x765238, cityWell, kSimple, nullptr},
        {"citygarden", "Garden", 3, 0x9b4c42, cityGarden, kSimple, nullptr},
        {"cityfield", "Farm plot", 3, 0xa98d4f, cityField, kSimple, nullptr},
        {"cityfarmland", "Farmland", 6, 0x9c8a56, cityFarmland, kFlat, nullptr},
        {"cityarena", "Arena", 2, 0x988b7a, cityArena, kSimple, nullptr},
        {"citypit", "Fighting ring", 1, 0x81684d, cityPit, kSimple, nullptr},
        {"citywagon", "Wagon", 3, 0xb5aa8e, cityWagon, kSimple, nullptr},
        {"citytree", "Street tree", 3, 0x506632, cityTree, kSimple, nullptr},
    };
    return all;
}

} // namespace dnd::stamps
