// What is left of older days (#555): ruins in the jungle, a lost city, a dragon's bones.

#include "core/stamp_landmarks.h"
#include "core/stamp_parts.h"
#include "core/world_paint_piece.h"

#include <algorithm>
#include <cmath>

namespace dnd::stamps {

namespace {

constexpr float kPi = 3.14159265f;

// A round tower with its top broken off.
void stump(Model& m, V foot, float r, float h, float ragged, Paint p, int salt) {
    constexpr int kSides = 14;
    const auto top = [&](int i) { return h * (1 - ragged * m.chance(salt + i % kSides)); };
    m.part();
    for (int i = 0; i < kSides; ++i) {
        const float a = 2 * kPi * static_cast<float>(i) / kSides, b = 2 * kPi * static_cast<float>(i + 1) / kSides;
        const V p0 = foot + V{r * 1.1f * std::cos(a), r * 1.1f * std::sin(a), 0},
                q0 = foot + V{r * 1.1f * std::cos(b), r * 1.1f * std::sin(b), 0};
        const V p1 = foot + V{r * std::cos(a), r * std::sin(a), top(i)},
                q1 = foot + V{r * std::cos(b), r * std::sin(b), top(i + 1)};
        m.face({p1, q1, q0, p0}, p);
        m.face({p1, q1, foot + V{r * 0.6f * std::cos(b), r * 0.6f * std::sin(b), top(i + 1) - 1},
                foot + V{r * 0.6f * std::cos(a), r * 0.6f * std::sin(a), top(i) - 1}},
               p);
    }
    m.part();
    m.drum(foot + V{0, 0, h * (1 - ragged) - 3}, r * 0.62f, r * 0.62f, 0.1f, kDark, kSides);
}

void moss(Model& m, V at, float r, Paint p, int salt) { // it hangs down from there
    m.part();
    for (int i = 0; i < 8; ++i) {
        const float a = 2.4f * static_cast<float>(i), q = r * (0.28f + 0.25f * m.chance(salt + i));
        m.ball(at + V{r * 0.6f * std::cos(a), r * 0.6f * std::sin(a), -r * 0.9f * m.chance(salt + 20 + i)},
               {q, q, q * 1.2f}, p, 0.25f);
    }
}

void rubble(Model& m, float spread, int count, Paint p, int salt) {
    for (int i = 0; i < count; ++i) {
        const float a = 2 * kPi * m.chance(salt + i), d = spread * (0.45f + 0.6f * m.chance(salt + 50 + i)),
                    s = 0.9f + 1.7f * m.chance(salt + 100 + i);
        m.at({d * std::cos(a), d * std::sin(a), 0}, 3 * m.chance(salt + 150 + i));
        m.part();
        m.box({-s, -s * 0.7f, 0}, {2 * s, 1.4f * s, s}, p);
        m.at({0, 0, 0});
    }
}

} // namespace

void jungleRuins(Model& m, std::uint32_t color, int variant) {
    const Paint stone = mainOf(Stuff::Stone, color), green{Stuff::Leaf, 0x5f7a30}, deep{Stuff::Leaf, 0x4a6b3a};
    if (variant == 0) { // a close group of great round towers
        int n = 0;
        for (const auto& [x, y, r, h] :
             {std::tuple{-3.0f, -16.0f, 11.0f, 46.0f}, std::tuple{-24.0f, -7.0f, 9.0f, 35.0f},
              std::tuple{18.0f, -13.0f, 9.0f, 33.0f}, std::tuple{-8.0f, 7.0f, 8.0f, 27.0f},
              std::tuple{11.0f, 7.0f, 8.0f, 30.0f}, std::tuple{-22.0f, 18.0f, 6.0f, 15.0f},
              std::tuple{27.0f, 10.0f, 6.0f, 17.0f}}) {
            stump(m, {x, y, 0}, r, h, 0.16f, stone, 40 * n);
            for (const float t : {0.35f, 0.6f, 0.82f}) { // ledges around it
                m.part();
                m.drum({x, y, h * t}, r * 1.1f, r * 1.1f, 1.3f, stone);
            }
            opening(m, n % 2, (n % 2 ? x : y) + r * 1.04f, n % 2 ? y : x, h * 0.42f, r * 0.36f, h * 0.14f, true);
            const float a = 0.2f + 1.3f * m.chance(n + 900);
            moss(m, {x + r * std::cos(a), y + r * std::sin(a), h * 0.84f}, r * 0.5f, n % 2 ? green : deep,
                 600 + n * 30);
            ++n;
        }
        for (const V b : {V{-33, 6, 0}, V{1, 20, 0}, V{34, -4, 0}, V{19, 21, 0}}) bush(m, b.x, b.y, 4, green);
        rubble(m, 33, 14, stone, 300);
    } else if (variant == 1) { // a temple in steps, with a house of stone on top
        for (int i = 0; i < 4; ++i) {
            const float r = 27 - 5.2f * static_cast<float>(i);
            m.part();
            m.block({-r, -r, 7.5f * static_cast<float>(i)}, {2 * r, 2 * r, 7.5f}, 1.1f, stone);
            m.part();
            m.box({-r + 0.4f, -r + 0.4f, 7.5f * static_cast<float>(i) + 6.3f}, {2 * r - 0.8f, 2 * r - 0.8f, 1.4f},
                  stone);
        }
        for (int i = 0; i < 14; ++i) {
            m.part();
            m.box({-5, 35 - 1.7f * static_cast<float>(i), 0}, {10, 1.8f, 2.15f * static_cast<float>(i + 1)}, stone);
        }
        m.part();
        m.block({-9, -9, 30}, {18, 18, 12}, 0.6f, stone);
        m.part();
        m.box({-11, -11, 42}, {22, 22, 2.4f}, stone);
        m.part();
        m.block({-8, -8, 44.4f}, {16, 16, 7}, 2.5f, stone);
        for (const float t : {-4.5f, 4.5f}) opening(m, 1, 8.6f, t, 30, 3.2f, 8, false);
        opening(m, 0, 8.6f, 0, 30, 5, 9, false);
        int n = 0;
        for (const V a : {V{25, 8, 7}, V{19, 19, 15}, V{-17, 21, 14}, V{10, 14, 23}, V{11, 3, 43}, V{-9, 11, 43},
                          V{26, -14, 7}, V{-24, 26, 6}}) {
            moss(m, a, 5, n % 2 ? deep : green, 700 + 30 * n);
            ++n;
        }
        tree(m, 31, 24, 15, green), tree(m, -32, 21, 14, green);
        bush(m, 33, 2, 4, deep), bush(m, 13, 35, 4, green);
        rubble(m, 37, 12, stone, 300);
    } else { // spires with the forest growing over them
        int n = 0;
        for (const auto& [x, y, r, h] : {std::tuple{-17.0f, -12.0f, 8.0f, 54.0f},
                                         std::tuple{13.0f, -17.0f, 8.0f, 60.0f}, std::tuple{0.0f, -2.0f, 7.0f, 37.0f},
                                         std::tuple{24.0f, 1.0f, 6.0f, 32.0f}, std::tuple{-25.0f, 9.0f, 6.0f, 28.0f},
                                         std::tuple{5.0f, 17.0f, 6.0f, 22.0f}, std::tuple{-9.0f, 18.0f, 5.0f, 17.0f}}) {
            float w = r, z = 0;
            for (int i = 0; i < 4; ++i) { // each part narrower than the one it stands on
                const float tall = h * (0.34f - 0.06f * static_cast<float>(i));
                if (i < 3) {
                    m.part();
                    m.drum({x, y, z}, w * 1.05f, w * 0.88f, tall, stone, 8);
                    m.part();
                    m.drum({x, y, z + tall - 1}, w * 1.08f, w * 1.08f, 1.4f, stone, 8);
                } else
                    stump(m, {x, y, z}, w, tall, 0.55f, stone, 40 * n);
                if (i < 3 && m.chance(n * 7 + i) < 0.8f) {
                    const float a = 0.1f + 1.4f * m.chance(n * 7 + i + 200);
                    moss(m, {x + w * std::cos(a), y + w * std::sin(a), z + tall}, w * 0.62f, (n + i) % 2 ? deep : green,
                         800 + n * 60 + i * 20);
                }
                z += tall, w *= 0.74f;
            }
            opening(m, n % 2, (n % 2 ? x : y) + r * 1.0f, n % 2 ? y : x, 0, r * 0.5f, h * 0.15f, true);
            ++n;
        }
        for (const V b : {V{-34, -3, 0}, V{17, 24, 0}, V{33, 12, 0}, V{-22, 25, 0}, V{0, 30, 0}})
            bush(m, b.x, b.y, 4.4f, green);
    }
}

void lostCity(Model& m, std::uint32_t color, int variant) {
    const Paint stone = mainOf(Stuff::Stone, color);
    const auto arch = [&](float x, float y, float h) { // a gate on its own
        for (const float s : {-1.0f, 1.0f}) {
            m.part();
            m.box({x + s * 5 - 1.7f, y - 1.7f, 0}, {3.4f, 3.4f, h}, stone);
        }
        Line l;
        for (int i = 0; i <= 8; ++i) {
            const float a = kPi * static_cast<float>(i) / 8;
            l.push_back({x - 5 * std::cos(a), y, h + 5 * std::sin(a)});
        }
        m.part();
        m.tube(l, {1.7f}, stone);
    };
    if (variant == 0) { // halls and towers, worn down by sand
        wall(m, {-30, -22, 0}, {10, -24, 0}, {12, 17, 9, 14, 6, 11, 4}, 3, stone);
        wall(m, {-31, -21, 0}, {-33, 14, 0}, {12, 8, 13, 5, 9, 3}, 3, stone);
        stump(m, {-31, -22, 0}, 6, 27, 0.35f, stone, 1), stump(m, {17, -22, 0}, 6.4f, 35, 0.3f, stone, 40),
            stump(m, {-3, -9, 0}, 7.4f, 40, 0.28f, stone, 80), stump(m, {31, -6, 0}, 4.8f, 19, 0.4f, stone, 120);
        wall(m, {-20, -2, 0}, {-20, 16, 0}, {15, 11, 16, 6}, 2.8f, stone);
        wall(m, {-20, -2, 0}, {-8, -2, 0}, {15, 9, 13}, 2.8f, stone);
        wall(m, {9, 0, 0}, {25, 1, 0}, {16, 12, 17, 9, 5}, 2.8f, stone);
        wall(m, {9, 0, 0}, {9, 15, 0}, {16, 10, 6, 8, 3}, 2.8f, stone);
        arch(-6, 21, 11);
        wall(m, {1, 21, 0}, {14, 22, 0}, {11, 7, 9, 3}, 2.8f, stone);
        wall(m, {-27, 23, 0}, {-13, 21, 0}, {3, 7, 6, 11}, 2.8f, stone);
        stump(m, {26, 18, 0}, 4.6f, 13, 0.5f, stone, 160);
        rubble(m, 36, 26, stone, 300);
    } else { // a ring of broken walls with a field of stones inside
        for (int i = 0; i < 11; ++i) {
            if (i == 2 || i == 7) continue;
            const float a = 2 * kPi * static_cast<float>(i) / 11, b = a + 0.46f;
            wall(m, {35 * std::cos(a), 31 * std::sin(a), 0}, {35 * std::cos(b), 31 * std::sin(b), 0},
                 {4 + 7 * m.chance(i), 8 + 8 * m.chance(i + 20), 3 + 9 * m.chance(i + 40), 2 + 5 * m.chance(i + 60)},
                 2.8f, stone);
        }
        for (const auto& [x, y, r, h] :
             {std::tuple{-12.0f, -12.0f, 6.0f, 24.0f}, std::tuple{11.0f, -14.0f, 5.0f, 17.0f},
              std::tuple{17.0f, 6.0f, 5.4f, 21.0f}, std::tuple{-17.0f, 9.0f, 4.6f, 13.0f}})
            stump(m, {x, y, 0}, r, h, 0.45f, stone, static_cast<int>(x + 50) * 20);
        arch(0, 10, 9);
        for (int i = 0; i < 7; ++i) {
            m.part();
            const float x = -8 + 3.4f * static_cast<float>(i), h = 4 + 10 * m.chance(i + 80);
            m.drum({x, -2, 0}, 1.1f, 1, h, stone, 10);
        }
        rubble(m, 34, 30, stone, 500);
        rubble(m, 16, 12, stone, 700);
    }
}

void dragonBones(Model& m, std::uint32_t color, int variant) {
    const Paint bone = mainOf(Stuff::Plaster, color);
    const auto lone = [&](V a, V b, float r) { // a long bone, thick at both ends
        m.part();
        m.tube({a, a + (b - a) * 0.15f, a + (b - a) * 0.5f, a + (b - a) * 0.85f, b},
               {r * 1.5f, r, r * 0.75f, r, r * 1.5f}, bone);
    };
    const auto skull = [&](V at, float turn, float k) {
        m.at(at, turn, k);
        m.part();
        m.ball({0, 0, 4.4f}, {6, 4.8f, 4}, bone, 0.06f);
        m.tube({{3, 0, 4.4f}, {9, 0, 3.9f}, {15, 0, 3}}, {3.6f, 2.7f, 1.9f}, bone, 0.85f);
        m.part();
        m.tube({{1, 0, 1}, {8, 0, 0.9f}, {14.5f, 0, 0.8f}}, {2.8f, 1.9f, 1.2f}, bone, 0.6f);
        for (const float s : {-1.0f, 1.0f}) {
            m.part();
            m.ball({3.4f, 3.6f * s, 5.3f}, {1.5f, 1.1f, 1.3f}, kDark);
            m.part();
            m.tube(bend({{-3, 2.8f * s, 6.6f}, {-9, 4.6f * s, 9.5f}, {-15, 5 * s, 9}, {-20, 3.6f * s, 11}}),
                   {1.5f, 1.1f, 0.7f, 0.1f}, bone);
            for (int i = 0; i < 4; ++i) {
                m.part();
                const float x = 6.5f + 2.3f * static_cast<float>(i);
                m.cone({x, s * (2.2f - 0.3f * static_cast<float>(i)), 0.4f}, 0.5f, 2.6f, bone, 5);
            }
        }
        m.at({0, 0, 0});
    };
    // Its spine, and ribs to both sides where `from` <= t <= `to`.
    const auto spine = [&](const Line& through, float from, float to, float tall, float wide) {
        const Line l = bend(through, 8);
        const std::size_t n = l.size();
        for (std::size_t i = 0; i + 1 < n; i += 2) {
            const float t = static_cast<float>(i) / static_cast<float>(n - 1),
                        r = 1.0f + 1.1f * std::sin(kPi * std::min(1.0f, 0.15f + t * 0.8f));
            m.part();
            m.ball(l[i], {r * 1.15f, r * 1.15f, r}, bone, 0.1f);
            m.part();
            m.cone(l[i] + V{0, 0, r * 0.6f}, r * 0.5f, r * 1.7f, bone, 5);
            if (t < from || t > to || i % 4) continue;
            const V d = unit(l[std::min(i + 1, n - 1)] - l[i ? i - 1 : 0]), side = unit(V{-d.y, d.x, 0});
            const float u = (t - from) / (to - from), k = std::sin(kPi * (0.2f + 0.65f * u));
            for (const float s : {-1.0f, 1.0f}) {
                if (m.chance(static_cast<int>(i) + (s > 0 ? 70 : 0)) < 0.12f) continue; // some are gone
                const V o = side * s;
                m.part();
                m.tube(bend({l[i], l[i] + o * (wide * 0.6f * k) + V{0, 0, tall * 0.5f * k},
                             l[i] + o * (wide * k) + V{0, 0, tall * 0.15f * k},
                             V{l[i].x, l[i].y, 0} + o * (wide * 0.8f * k)}),
                       {0.95f, 0.8f, 0.6f, 0.15f}, bone);
            }
        }
    };
    if (variant == 0) { // curled up where it died
        spine({{21, 15, 3},
               {12, 22, 4},
               {-3, 20, 7},
               {-15, 9, 10},
               {-17, -7, 9.5f},
               {-5, -18, 6},
               {12, -17, 3},
               {24, -8, 2},
               {31, 4, 1}},
              0.22f, 0.6f, 9, 11);
        skull({24, 15, 0}, 0.25f, 1.05f);
        for (const V a : {V{-24, 18, 0}, V{4, -2, 0}}) lone(a + V{0, 0, 1.4f}, a + V{11, 5, 1.4f}, 1.3f);
        // One wing, its fingers on the ground.
        for (const V tip : {V{-44, -12, 0.8f}, V{-40, -24, 0.8f}, V{-29, -32, 0.8f}}) {
            m.part();
            m.tube(bend({{-17, -6, 8}, {(tip.x - 17) / 2, (tip.y - 6) / 2 - 2, 6}, tip}), {1.2f, 0.9f, 0.2f}, bone);
        }
    } else { // stretched out, its ribs standing like a hall
        spine({{34, 2, 3}, {22, -3, 5}, {8, 2, 10}, {-10, 1, 11}, {-25, -6, 6}, {-37, -1, 2.5f}, {-46, 10, 1}}, 0.24f,
              0.66f, 12, 15);
        skull({36, 2, 0}, 0.1f, 1.2f);
        lone({2, 24, 1.5f}, {15, 29, 1.5f}, 1.5f), lone({-26, 15, 1.5f}, {-16, 23, 1.5f}, 1.4f),
            lone({12, -24, 1.5f}, {24, -20, 1.5f}, 1.4f);
    }
    for (int i = 0; i < 10; ++i)
        bush(m, 36 * std::cos(2.4f * static_cast<float>(i)) * (0.5f + 0.5f * m.chance(i)),
             28 * std::sin(2.4f * static_cast<float>(i)) * (0.5f + 0.5f * m.chance(i + 9)), 1.3f);
}

} // namespace dnd::stamps
